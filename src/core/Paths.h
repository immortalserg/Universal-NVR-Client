#pragma once

#include <QString>

namespace rl {

// Application directories (XDG-compliant via QStandardPaths). Created on first use.
struct Paths {
    static QString dataDir();      // ~/.local/share/universal-nvr-client
    static QString configDir();    // ~/.config/universal-nvr-client
    static QString databaseFile(); // <dataDir>/universal-nvr.db
    static QString recordingsDir(); // ~/Videos/UniversalNVR (user-changeable later)
    static QString thumbnailsDir(); // <dataDir>/thumbnails (event snapshots)
    static QString logDir();       // $XDG_STATE_HOME/universal-nvr-client (~/.local/state/…)
    static QString logFile();      // <logDir>/universal-nvr-client.log (this run; .1 = last run)
};

} // namespace rl
