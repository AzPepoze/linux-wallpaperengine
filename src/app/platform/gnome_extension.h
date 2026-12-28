#ifndef GNOME_EXTENSION_H
#define GNOME_EXTENSION_H

// Copies the bundled lwe-gnome GNOME Shell extension into the user's extensions folder and enables it.
// Runs when GNOME is detected or force is set. A copy at least as new as the bundled one is kept unless force is set.
// False only when the extension was needed and could not be installed.
bool ensureGnomeExtension(bool force);

#endif  // GNOME_EXTENSION_H
