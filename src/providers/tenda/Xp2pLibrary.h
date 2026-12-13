#pragma once
#include <QLibrary>
#include <QFileInfo>
#include <QStringList>

namespace rl::tenda {
// Diagnostic loader only. Never invoke undocumented vendor functions.
class Xp2pLibrary {
public:
    bool open(const QString &path) {
        close();
        if (!QFileInfo(path).isAbsolute() || !QFileInfo(path).isFile()) {
            error_ = QStringLiteral("An explicit absolute SDK library path is required");
            return false;
        }
        library_.setFileName(path);
        if (!library_.load()) {
            error_ = library_.errorString();
            return false;
        }
        return true;
    }
    bool loaded() const { return library_.isLoaded(); }
    QString error() const { return error_; }
    QStringList missingSymbols(const QStringList &names) {
        QStringList missing;
        for (const auto &name : names)
            if (!loaded() || !library_.resolve(name.toLatin1().constData()))
                missing.append(name);
        return missing;
    }
    void close() {
        if (library_.isLoaded()) library_.unload();
        error_.clear();
    }
private:
    QLibrary library_;
    QString error_;
};
}
