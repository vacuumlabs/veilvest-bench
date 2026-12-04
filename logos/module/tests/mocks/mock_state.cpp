#include "mock_state.h"

namespace mock {

State& state() {
    static State value;
    return value;
}

void reset() {
    state() = State{};
}

}  // namespace mock
