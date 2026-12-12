#pragma once

#include <functional>
#include <QObject>

// Moves profiles and factory values from the per-user configuration of pre-2.0 versions to the
// daemon, once. The old keys are left in place as a backup
namespace Migration {

// True if there is something that hasn't been moved yet
bool needed();
// done(true) means everything was imported; on failure nothing is marked as migrated and it'll
// be tried again next start
void run(QObject *ctx, std::function<void(bool ok, QString error)> done);

} // namespace Migration
