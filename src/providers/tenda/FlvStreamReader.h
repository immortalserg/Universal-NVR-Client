#pragma once
#include <QByteArray>
#include <functional>

namespace rl::tenda {
// Incremental FLV framing; emits the original header and complete tags.
class FlvStreamReader {
public:
    using Receiver = std::function<void(const QByteArray &)>;
    bool feed(const QByteArray &bytes, const Receiver &receive) {
        if (failed_ || !receive) return false;
        if (bytes.size() > limit - buffer_.size()) return fail();
        buffer_ += bytes;
        if (!header_) {
            if (buffer_.size() < 9) return true;
            if (!buffer_.startsWith("FLV") || quint8(buffer_[3]) != 1) return fail();
            const auto offset = be(5,4);
            if (offset < 9 || offset > 65536) return fail();
            if (buffer_.size() < offset+4) return true;
            if (be(offset,4) != 0) return fail();
            auto packet = buffer_.left(offset+4);
            buffer_.remove(0,offset+4);
            header_ = true;
            receive(packet);
        }
        while (buffer_.size() >= 11) {
            const auto size = be(1,3);
            const auto total = size+15;
            if (total > limit) return fail();
            if (buffer_.size() < total) return true;
            if (be(11+size,4) != size+11) return fail();
            auto packet = buffer_.left(total);
            buffer_.remove(0,total);
            receive(packet);
        }
        return true;
    }
    void reset() { buffer_.clear(); header_=false; failed_=false; }
private:
    static constexpr qsizetype limit = 16*1024*1024;
    quint32 be(qsizetype offset,int count) const {
        quint32 value=0;
        for(int i=0;i<count;++i) value=(value<<8)|quint8(buffer_[offset+i]);
        return value;
    }
    bool fail() { failed_=true; buffer_.clear(); return false; }
    QByteArray buffer_;
    bool header_=false, failed_=false;
};
}
