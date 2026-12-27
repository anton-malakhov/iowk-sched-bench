#pragma once

#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace iowq {

// Minimal append-only JSON writer with deterministic field order.
class JsonBuilder {
public:
    JsonBuilder() { out_.reserve(4096); }

    void begin_object() { prefix(); out_.push_back('{'); stack_.push_back({true, true}); }
    void end_object() { out_.push_back('}'); stack_.pop_back(); }
    void begin_array() { prefix(); out_.push_back('['); stack_.push_back({false, true}); }
    void end_array() { out_.push_back(']'); stack_.pop_back(); }

    void key(std::string_view k) {
        prefix();
        append_string(k);
        out_.push_back(':');
        pending_key_ = true;
    }

    void value(std::nullptr_t) { prefix(); out_ += "null"; }
    void value(bool v) { prefix(); out_ += (v ? "true" : "false"); }
    void value(int v) { prefix(); out_ += std::to_string(v); }
    void value(unsigned v) { prefix(); out_ += std::to_string(v); }
    void value(long v) { prefix(); out_ += std::to_string(v); }
    void value(unsigned long v) { prefix(); out_ += std::to_string(v); }
    void value(long long v) { prefix(); out_ += std::to_string(v); }
    void value(unsigned long long v) { prefix(); out_ += std::to_string(v); }
    void value(double v) {
        prefix();
        if (!std::isfinite(v)) {
            out_ += "null";
        } else {
            char buf[64];
            auto r = std::to_chars(buf, buf + sizeof(buf), v, std::chars_format::general, 12);
            out_.append(buf, r.ptr);
        }
    }
    void value(float v) { value(static_cast<double>(v)); }
    void value(std::string_view s) { prefix(); append_string(s); }
    void value(const std::string& s) { value(std::string_view(s)); }
    void value(const char* s) { value(s ? std::string_view(s) : std::string_view("")); }

    void kv(std::string_view k, std::nullptr_t v) { key(k); value(v); }
    void kv(std::string_view k, bool v) { key(k); value(v); }
    void kv(std::string_view k, int v) { key(k); value(v); }
    void kv(std::string_view k, unsigned v) { key(k); value(v); }
    void kv(std::string_view k, long v) { key(k); value(v); }
    void kv(std::string_view k, unsigned long v) { key(k); value(v); }
    void kv(std::string_view k, long long v) { key(k); value(v); }
    void kv(std::string_view k, unsigned long long v) { key(k); value(v); }
    void kv(std::string_view k, double v) { key(k); value(v); }
    void kv(std::string_view k, float v) { key(k); value(v); }
    void kv(std::string_view k, const std::string& v) { key(k); value(v); }
    void kv(std::string_view k, std::string_view v) { key(k); value(v); }
    void kv(std::string_view k, const char* v) { key(k); value(v); }

    template <typename T>
    void kv_opt(std::string_view k, const std::optional<T>& v) {
        key(k);
        if (v.has_value()) value(*v);
        else value(nullptr);
    }

    template <typename T>
    void value_array(const std::vector<T>& vec) {
        begin_array();
        for (const auto& v : vec) value(v);
        end_array();
    }

    void raw_value(std::string_view raw) {
        prefix();
        out_.append(raw);
    }

    void raw_kv(std::string_view k, std::string_view raw) {
        key(k);
        raw_value(raw);
    }

    std::string str() const { return out_; }

private:
    struct Container {
        bool is_object;
        bool first;
    };

    void prefix() {
        if (pending_key_) {
            pending_key_ = false;
            return;
        }
        if (!stack_.empty()) {
            if (!stack_.back().first) out_.push_back(',');
            stack_.back().first = false;
        }
    }
    void append_string(std::string_view s) {
        out_.push_back('"');
        for (unsigned char c : s) {
            switch (c) {
                case '"': out_ += "\\\""; break;
                case '\\': out_ += "\\\\"; break;
                case '\b': out_ += "\\b"; break;
                case '\f': out_ += "\\f"; break;
                case '\n': out_ += "\\n"; break;
                case '\r': out_ += "\\r"; break;
                case '\t': out_ += "\\t"; break;
                default:
                    if (c < 0x20) {
                        char buf[8];
                        std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                        out_ += buf;
                    } else {
                        out_.push_back(static_cast<char>(c));
                    }
            }
        }
        out_.push_back('"');
    }

    std::string out_;
    std::vector<Container> stack_;
    bool pending_key_ = false;
};

}  // namespace iowq
