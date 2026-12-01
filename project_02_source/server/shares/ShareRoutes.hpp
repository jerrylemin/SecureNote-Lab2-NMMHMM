#pragma once
#include <memory>

namespace sn {
class Accounts;
class NoteStorage;
class Shares;
void registerShareRoutes(std::shared_ptr<Accounts> accounts, std::shared_ptr<Shares> shares,
                         std::shared_ptr<NoteStorage> notes);
}
