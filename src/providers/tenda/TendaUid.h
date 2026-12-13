#pragma once
#include <QString>

namespace rl::tenda {
enum class Backend { Unknown, TencentXp2p, AlibabaLinkVisual };

struct Uid {
    QString value;
    bool valid() const {
        if (value.size() < 4 || value.size() > 128) return false;
        for (const auto c : value)
            if (!((c >= u'A' && c <= u'Z') || (c >= u'a' && c <= u'z') ||
                  (c >= u'0' && c <= u'9') || c == u'-' || c == u'_')) return false;
        return true;
    }
    bool hasLbPrefix() const { return valid() && value.startsWith(QStringLiteral("LB"), Qt::CaseInsensitive); }
    static Uid parse(const QString &input) { return {input.trimmed()}; }
};

// Prefix alone does not establish the cloud backend. Require verified
// device metadata or an explicitly configured backend.
inline Backend selectBackend(const Uid &uid, Backend verifiedBackend = Backend::Unknown)
{
    return uid.valid() ? verifiedBackend : Backend::Unknown;
}
}
