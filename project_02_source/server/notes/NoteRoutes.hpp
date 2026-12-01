#pragma once

#include <memory>

namespace sn {
class Accounts;
class NoteStorage;
void registerNoteRoutes(std::shared_ptr<Accounts> accounts, std::shared_ptr<NoteStorage> notes);
}
