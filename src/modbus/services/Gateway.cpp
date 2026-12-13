#include "Gateway.h"
#include <string.h>
#include "../core/Pdu.h"
namespace modbus {
Gateway::Gateway(Port& downstream, Port& upstream, Clock clock, uint32_t timeoutMs)
    : downstream_(downstream), upstreamClient_(upstream, clock, timeoutMs) {}
bool Gateway::begin() {
    return downstream_.begin() && upstreamClient_.begin();
}
bool Gateway::addRoute(uint8_t downstreamUnit, uint8_t upstreamUnit) {
    if (downstreamUnit > 247 || upstreamUnit > 247) return false;
    for (uint8_t i = 0; i < MODBUS_MAX_ROUTES; ++i) {
        if (routes_[i].used && routes_[i].downstream == downstreamUnit) {
            routes_[i].upstream = upstreamUnit;
            return true;
        }
    }
    for (uint8_t i = 0; i < MODBUS_MAX_ROUTES; ++i) {
        if (!routes_[i].used) {
            routes_[i] = Route{true, downstreamUnit, upstreamUnit};
            return true;
        }
    }
    return false;
}
int8_t Gateway::routeFor(uint8_t unit) const {
    for (uint8_t i = 0; i < MODBUS_MAX_ROUTES; ++i) {
        if (routes_[i].used && routes_[i].downstream == unit) return static_cast<int8_t>(i);
    }
    return -1;
}
Gateway::Context* Gateway::freeContext() {
    for (uint8_t i = 0; i < MODBUS_GATEWAY_PENDING; ++i) {
        if (!contexts_[i].used) return &contexts_[i];
    }
    return nullptr;
}
void Gateway::sendException(const Frame& request, uint8_t code) {
    Frame response = request;
    response.response = true;
    response.pdu[0] = static_cast<uint8_t>(request.pdu[0] | 0x80U);
    response.pdu[1] = code;
    response.size = 2;
    downstream_.send(response);
}
void Gateway::onUpstream(void* raw, Result result, const Frame& response) {
    Context* context = static_cast<Context*>(raw);
    if (!context || !context->used || !context->owner) return;
    Gateway* self = context->owner;
    Frame out;
    out.unit = context->unit;
    out.transactionId = context->transactionId;
    out.peer = context->peer;
    out.response = true;
    if (result == Result::Ok && response.size > 0) {
        out.size = response.size;
        memcpy(out.pdu, response.pdu, response.size);
    } else if (result == Result::ExceptionReceived && response.size >= 2) {
        out.size = response.size;
        memcpy(out.pdu, response.pdu, response.size);
    } else {
        uint8_t code = 0x04;
        if (result == Result::Timeout) code = 0x0B;
        else if (result == Result::Busy) code = 0x06;
        out.pdu[0] = static_cast<uint8_t>(context->function | 0x80U);
        out.pdu[1] = code;
        out.size = 2;
    }
    self->downstream_.send(out);
    context->used = false;
    self->pump();
}
bool Gateway::enqueue(const Frame& request, uint8_t upstreamUnit, bool broadcast) {
    if (queueCount_ >= kGatewayQueue) return false;
    QueueItem& item = queue_[(queueHead_ + queueCount_) % kGatewayQueue];
    item.frame = request;
    item.upstreamUnit = upstreamUnit;
    item.broadcast = broadcast;
    item.used = true;
    ++queueCount_;
    return true;
}
void Gateway::pump() {
    while (queueCount_ > 0) {
        QueueItem& item = queue_[queueHead_];
        if (!item.used) { queueHead_ = static_cast<uint8_t>((queueHead_ + 1) % kGatewayQueue); --queueCount_; continue; }
        Frame up = item.frame;
        up.unit = item.upstreamUnit;
        up.transactionId = 0;
        up.peer = 0;
        up.response = false;
        if (item.broadcast) {
            up.unit = 0;  // broadcast address is always 0, independent of route
            if (!upstreamClient_.requestRaw(up, nullptr, nullptr)) {
                if (upstreamClient_.lastError() == Result::Busy) return;  // retry later
                // Invalid broadcast (for example a read): drop it silently.
            }
            item.used = false;
            queueHead_ = static_cast<uint8_t>((queueHead_ + 1) % kGatewayQueue);
            --queueCount_;
            continue;
        }
        Context* context = freeContext();
        if (!context) return;
        context->used = true;
        context->owner = this;
        context->unit = item.frame.unit;
        context->function = item.frame.pdu[0];
        context->transactionId = item.frame.transactionId;
        context->peer = item.frame.peer;
        if (!upstreamClient_.requestRaw(up, &Gateway::onUpstream, context)) {
            context->used = false;
            if (upstreamClient_.lastError() == Result::Busy) return;  // retry later
            // Refused for good (for example the upstream link is lost): answer
            // it as the direct path does and drop it, so it cannot block the
            // requests queued behind it.
            sendException(item.frame, 0x04);
            item.used = false;
            queueHead_ = static_cast<uint8_t>((queueHead_ + 1) % kGatewayQueue);
            --queueCount_;
            continue;
        }
        item.used = false;
        queueHead_ = static_cast<uint8_t>((queueHead_ + 1) % kGatewayQueue);
        --queueCount_;
    }
}
void Gateway::task() {
    downstream_.task();
    upstreamClient_.task();
    pump();
    while (Frame* requestPtr = downstream_.receive()) {
        Frame& request = *requestPtr;
        if (request.size == 0) continue;
        const int8_t route = routeFor(request.unit);
        if (route < 0) {
            if (!downstream_.isSerialLine()) {
                sendException(request, 0x0A);
            }
            continue;
        }
        if (request.broadcast) {
            if (!upstreamClient_.isSerialLine()) continue;  // TCP has no broadcast
            Frame up = request;
            up.unit = 0;
            up.transactionId = 0;
            up.peer = 0;
            if (!upstreamClient_.requestRaw(up, nullptr, nullptr)) {
                if (upstreamClient_.lastError() == Result::Busy) {
                    enqueue(request, 0, true);
                }
                // A broadcast read is rejected by Client and simply dropped.
            }
            continue;
        }
        Context* context = freeContext();
        if (!context) {
            if (!enqueue(request, routes_[route].upstream)) sendException(request, 0x06);
            continue;
        }
        context->used = true;
        context->owner = this;
        context->unit = request.unit;
        context->function = request.pdu[0];
        context->transactionId = request.transactionId;
        context->peer = request.peer;
        Frame up = request;
        up.unit = routes_[route].upstream;
        up.transactionId = 0;
        up.peer = 0;
        up.response = false;
        if (!upstreamClient_.requestRaw(up, &Gateway::onUpstream, context)) {
            context->used = false;
            if (upstreamClient_.lastError() == Result::Busy) {
                if (!enqueue(request, routes_[route].upstream)) sendException(request, 0x06);
            } else {
                sendException(request, 0x04);
            }
        } else {
            pump();
        }
    }
}
}
