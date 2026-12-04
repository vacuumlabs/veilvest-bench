// rpcCall replaced at link time: answers from mock::State::rpc, no network.

#include "mock_state.h"
#include "rpc.h"

namespace veilvest {

std::string rpcCall(const std::string&, const std::string& method, const std::string&) {
    mock::state().rpcMethods.push_back(method);
    const auto it = mock::state().rpc.find(method);
    return it != mock::state().rpc.end() ? it->second : std::string();
}

}  // namespace veilvest
