// veilvest_ffi replaced at link time (mockCLibs): each function returns mock::State::ffi[name]
// and records its request. veilvest_image_id returns the binary's content as its image id.

#include <cstdlib>
#include <cstring>
#include <string>

#include "mock_state.h"

extern "C" {
#include "veilvest_ffi.h"
}

using mock::state;

namespace {

char* reply(const std::string& name, const std::string& request) {
    state().ffiRequests[name].push_back(request);
    const auto it = state().ffi.find(name);
    const std::string body = it != state().ffi.end() ? it->second : R"({"status":"error","error":"internal_error"})";
    return strdup(body.c_str());
}

std::string text(const char* value) {
    return value != nullptr ? value : "";
}

}  // namespace

extern "C" {

char* veilvest_plan_create(const char* request) { return reply("veilvest_plan_create", text(request)); }
char* veilvest_plan_claim(const char* request) { return reply("veilvest_plan_claim", text(request)); }
char* veilvest_plan_cancel(const char* request) { return reply("veilvest_plan_cancel", text(request)); }
char* veilvest_decode_schedule(const char* state, uint64_t at) {
    return reply("veilvest_decode_schedule", text(state) + "@" + std::to_string(at));
}
char* veilvest_decode_creator_state(const char* state) { return reply("veilvest_decode_creator_state", text(state)); }
char* veilvest_decode_clock(const char* state) { return reply("veilvest_decode_clock", text(state)); }
char* veilvest_clock_ids(void) { return reply("veilvest_clock_ids", ""); }
char* veilvest_decode_holding(const char* state) { return reply("veilvest_decode_holding", text(state)); }
char* veilvest_schedule_ids(const char* vesting, const char* creator, uint64_t batch, uint32_t count) {
    return reply("veilvest_schedule_ids",
                 text(vesting) + "/" + text(creator) + "/" + std::to_string(batch) + "/" + std::to_string(count));
}
char* veilvest_image_id(const uint8_t* elf, uintptr_t len) {
    const std::string content(reinterpret_cast<const char*>(elf), len);
    return strdup((R"({"status":"ok","image_id":")" + content + R"("})").c_str());
}
void veilvest_free_string(char* value) { free(value); }

}  // extern "C"
