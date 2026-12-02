#pragma once
#include <QString>
#include <memory>

namespace sn::telemetry {
class OperatorPipe {
public:
    explicit OperatorPipe(QString database);
    ~OperatorPipe();
    void poll();
private:
    struct State;
    std::unique_ptr<State> state_;
};
}
