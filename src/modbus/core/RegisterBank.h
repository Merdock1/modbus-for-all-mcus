#pragma once
#include <stddef.h>
#include <stdint.h>
#include "../Config.h"
#include "Address.h"
#include "Result.h"
namespace modbus {
/**
 * Access policy for a mapped block.  Read-only blocks still answer reads,
 * but every write request is rejected with exception 03 (illegal data value).
 */
enum class BlockAccess : uint8_t {
    ReadWrite = 0,
    ReadOnly = 1
};

/**
 * Register table made of contiguous blocks owned by the application.
 * No per-register address table is stored; RAM cost is only the Block array
 * plus the user's value arrays.  This is the D-2 API.
 */
class RegisterBank {
  public:
    struct Block {
        Area area;
        uint16_t start;
        uint16_t* values;
        uint16_t count;
        BlockAccess access;
    };
    /**
     * Optional application policy called before a write is applied.  It can
     * reject a value with any Result (for example IllegalValue, ServerBusy or
     * ServerFailure) and the server maps it to the matching wire exception.
     * The callback must not call back into the bank.
     */
    typedef Result (*WriteValidator)(void* context, Area area, uint16_t address, uint16_t value);
    /** An empty bank: nothing mapped and no room to map anything. */
    RegisterBank() : RegisterBank(nullptr, 0) {}
    /**
     * A bank over storage the sketch owns.  The capacity has no default on
     * purpose: bank(blocks) must pick the array form below, never this one with
     * a capacity of zero.
     */
    RegisterBank(Block* blocks, uint8_t capacity);
    /**
     * The same, with the capacity taken from the array itself:
     *
     *     modbus::RegisterBank::Block blocks[3];
     *     modbus::RegisterBank bank(blocks);        // 3, counted by the compiler
     *
     * Writing the number twice is how a sketch ends up with blocks[4] and
     * bank(blocks, 5): the bank then writes past the array and the board
     * crashes at begin().  Prefer this form whenever the blocks are an array.
     */
    template <size_t N>
    explicit RegisterBank(Block (&blocks)[N]) : RegisterBank(blocks, static_cast<uint8_t>(N)) {}
    /** Map a contiguous block of any area (D-2 API). */
    bool addBlock(Area area, uint16_t start, uint16_t* values, uint16_t count);
    bool addBlock(Area area, uint16_t start, uint16_t* values, uint16_t count,
                  BlockAccess access);
    /** Shortcuts for the four areas; they only forward to addBlock(). */
    bool addHolding(uint16_t first, uint16_t* values, uint16_t count,
                    BlockAccess access = BlockAccess::ReadWrite) {
        return addBlock(Area::Holding, first, values, count, access);
    }
    bool addCoils(uint16_t first, uint16_t* values, uint16_t count,
                  BlockAccess access = BlockAccess::ReadWrite) {
        return addBlock(Area::Coil, first, values, count, access);
    }
    /** Input registers are answered by FC04 and never written by the master. */
    bool addInputs(uint16_t first, uint16_t* values, uint16_t count) {
        return addBlock(Area::Input, first, values, count, BlockAccess::ReadWrite);
    }
    /** Discrete inputs are answered by FC02 and never written by the master. */
    bool addDiscretes(uint16_t first, uint16_t* values, uint16_t count) {
        return addBlock(Area::DiscreteInput, first, values, count, BlockAccess::ReadWrite);
    }
    bool removeBlock(Area area, uint16_t start);
    bool setBlockAccess(Area area, uint16_t start, BlockAccess access);
    BlockAccess access(Address address) const;
    /**
     * Global write lock.  Useful for a maintenance/service mode: reads keep
     * working and every write is rejected with exception 03.
     */
    void setReadOnly(bool readOnly) { readOnly_ = readOnly; }
    bool isReadOnly() const { return readOnly_; }
    void setWriteValidator(WriteValidator validator, void* context = nullptr) {
        writeValidator_ = validator;
        writeValidatorContext_ = context;
    }
    /**
     * Check the full write policy for one register.  Returns Ok when the write
     * may proceed, IllegalAddress when the address is not mapped, IllegalValue
     * for a read-only/locked block, or the validator's own result.
     */
    Result checkWrite(Address address, uint16_t value) const;
    /**
     * Storage of a mapped address, or nullptr when it is not mapped.
     * Owner-side access: like update(), it bypasses ReadOnly and the validator.
     * The pointer stays valid while the block exists; removeBlock() and
     * clear() invalidate it.
     */
    uint16_t* pointer(Address address);
    /**
     * Application-side update.  It validates that the address is mapped but
     * intentionally ignores BlockAccess::ReadOnly, the global lock and the
     * remote WriteValidator: those protect the Modbus path, not the owner.
     * Used by Aggregator to refresh a read-only published map.
     */
    bool update(Address address, uint16_t value);
    bool update(Address address, const uint16_t* values, uint16_t count);
    bool write(Address address, uint16_t value);
    bool write(Address address, const uint16_t* values, uint16_t count);
    bool read(Address address, uint16_t& value) const;
    bool read(Address address, uint16_t* values, uint16_t count) const;
    bool contains(Address address) const;
    uint32_t count() const;
    uint8_t blockCount() const { return used_; }
    void clear() { used_ = 0; }
  private:
    Block* findBlock(Address address);
    const Block* findBlock(Address address) const;
    Block* blocks_;
    uint8_t capacity_;
    uint8_t used_ = 0;
    bool readOnly_ = false;
    WriteValidator writeValidator_ = nullptr;
    void* writeValidatorContext_ = nullptr;
};

/**
 * Convenience for tests and sketches that prefer explicit values instead of
 * hand-written block arrays.  It still stores contiguous values, not one
 * address entry per register.
 */
template <uint16_t N, uint8_t B = 16>
class StaticBank : public RegisterBank {
  public:
    StaticBank() : RegisterBank(blocks_, B) {}
    bool add(Address address, uint16_t value = 0, uint16_t count = 1,
             BlockAccess access = BlockAccess::ReadWrite) {
        if (count == 0 || usedValues_ + count > N) return false;
        uint16_t* values = values_ + usedValues_;
        for (uint16_t i = 0; i < count; ++i) values[i] = value;
        if (!addBlock(address.area, address.offset, values, count, access)) return false;
        usedValues_ = static_cast<uint16_t>(usedValues_ + count);
        return true;
    }
  private:
    uint16_t values_[N];
    Block blocks_[B];
    uint16_t usedValues_ = 0;
};
}
