#pragma once
// Minimal versioned binary serialization for the F4SE co-save. Little-endian,
// bounds-checked on read: a corrupt or truncated record fails cleanly instead of
// crashing the game.

#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

namespace dplc {

class ByteWriter {
public:
    template <class T>
    void pod(T v) {
        static_assert(std::is_trivially_copyable_v<T>);
        const auto* p = reinterpret_cast<const std::uint8_t*>(&v);
        buf_.insert(buf_.end(), p, p + sizeof(T));
    }
    void u8(std::uint8_t v) { pod(v); }
    void u32(std::uint32_t v) { pod(v); }
    void u64(std::uint64_t v) { pod(v); }
    void f32(float v) { pod(v); }
    void f64(double v) { pod(v); }
    void str(const std::string& s) {
        u32(static_cast<std::uint32_t>(s.size()));
        buf_.insert(buf_.end(), s.begin(), s.end());
    }

    const std::vector<std::uint8_t>& data() const { return buf_; }

private:
    std::vector<std::uint8_t> buf_;
};

class ByteReader {
public:
    ByteReader(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}
    explicit ByteReader(const std::vector<std::uint8_t>& v) : ByteReader(v.data(), v.size()) {}

    template <class T>
    bool pod(T& out) {
        static_assert(std::is_trivially_copyable_v<T>);
        if (!ok_ || size_ - pos_ < sizeof(T)) return fail();
        std::memcpy(&out, data_ + pos_, sizeof(T));
        pos_ += sizeof(T);
        return true;
    }
    bool u8(std::uint8_t& v) { return pod(v); }
    bool u32(std::uint32_t& v) { return pod(v); }
    bool u64(std::uint64_t& v) { return pod(v); }
    bool f32(float& v) { return pod(v); }
    bool f64(double& v) { return pod(v); }
    bool str(std::string& s, std::uint32_t maxLen = 1u << 16) {
        std::uint32_t n = 0;
        if (!u32(n) || n > maxLen || size_ - pos_ < n) return fail();
        s.assign(reinterpret_cast<const char*>(data_ + pos_), n);
        pos_ += n;
        return true;
    }
    // Guards element counts read from the file before allocating.
    bool count(std::uint32_t& n, std::uint32_t maxCount = 100000) {
        return u32(n) && (n <= maxCount || fail());
    }

    bool ok() const { return ok_; }
    bool atEnd() const { return pos_ == size_; }

private:
    bool fail() {
        ok_ = false;
        return false;
    }

    const std::uint8_t* data_;
    std::size_t size_;
    std::size_t pos_ = 0;
    bool ok_ = true;
};

}  // namespace dplc
