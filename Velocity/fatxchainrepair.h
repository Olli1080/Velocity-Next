#pragma once

#include <XboxInternals/Fatx/FatxDrive.h>

#include <QWidget>

// A file on a FATX drive whose cluster chain does not match its size (see
// FatxFileEntry::chainDamaged) can be read and removed, but not written until
// the chain is repaired, and the repair changes the drive. Tells the user what
// is wrong and what the repair does, and repairs only if they agree.
// Returns true when the chain is intact afterwards, false when the user
// declined or the repair failed (which it reports).
bool ConfirmFatxChainRepair(QWidget *parent, XboxInternals::FatxDrive &drive, XboxInternals::FatxFileEntry &entry);
