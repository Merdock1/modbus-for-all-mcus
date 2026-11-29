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
    if (downstreamUnit == 0 || downstreamUnit > 247) return false;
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
    for (uint8_t i = 0; i < MODBUS_MAX_ROUTES; ++i) {
        if (!contexts_[i].used) return &contexts_[i];
    }
    return nullptr;
}
void Gateway::sendException(const Frame& request, Result code) {
    Frame response = request;
    response.response = true;
    response.pdu[0] = static_cast<uint8_t>(request.pdu[0] | 0x80U);
    response.pdu[1] = static_cast<uint8_t>(code);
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
    } else {
        Result code = result;
        if (code == Result::Timeout) code = static_cast<Result>(0x0B);
        else if (code == Result::Busy) code = static_cast<Result>(0x06);
        else if (!isException(code)) code = Result::ServerFailure;
        out.pdu[0] = static_cast<uint8_t>(context->function | 0x80U);
        out.pdu[1] = static_cast<uint8_t>(code);
        out.size = 2;
    }
    self->downstream_.send(out);
    context->used = false;
}
void Gateway::task() {
    downstream_.task();
    upstreamClient_.task();
    Frame request;
    while (downstream_.receive(request)) {
        if (request.size == 0) continue;
        const int8_t route = routeFor(request.unit);
        if (route < 0) {
            sendException(request, Result::IllegalAddress);
            continue;
        }
        if (request.broadcast) {
            Frame up = request;
            up.unit = routes_[route].upstream;
            up.transactionId = 0;
            up.peer = 0;
            upstreamClient_.sendOnly(up);
            continue;
        }
        Context* context = freeContext();
        if (!context) {
            sendException(request, Result::Busy);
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
            sendException(request, Result::ServerFailure);
        }
    }
}
}
