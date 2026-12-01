#pragma once

#include <memory>

namespace sn {
class Accounts;
void registerAuthRoutes(std::shared_ptr<Accounts> accounts);
}
