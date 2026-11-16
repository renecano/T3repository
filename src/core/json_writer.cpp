#include "urban/core/json_writer.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <system_error>

#include "urban/core/text.hpp"

namespace urban::core::json {

Value& Value::set(std::string key, Value value) {
    Object& members = as_object();
    for (Member& member : members) {
        if (member.key == key) {
            member.value = std::move(value);
            return member.value;
        }
    }
    members.push_back(Member{std::move(key), std::move(value)});
    return members.back().value;
}

const Value* Value::find(std::string_view key) const {
    for (const Member& member : as_object()) {
        if (member.key == key) {
            return &member.value;
        }
    }
    return nullptr;
}

void Value::push_back(Value value) {
    as_array().push_back(std::move(value));
}

Value object(std::initializer_list<Member> members) {
    return Value(Object(members));
}

Value array(std::initializer_list<Value> items) {
    return Value(Array(items));
}

std::string escape(std::string_view text) {
    static constexpr std::array<char, 16> kHex = {'0', '1', '2', '3', '4', '5', '6', '7',
                                                  '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'};
    std::string out;
    out.reserve(text.size() + 8);
    std::size_t pos = 0;
    while (pos < text.size()) {
        const auto byte = static_cast<unsigned char>(text[pos]);
        if (byte >= 0x80U) {
            const std::size_t length = utf8_sequence_length(text, pos);
            if (length == 0) {
                out += "\\ufffd";  // byte inválido -> carácter de reemplazo
                ++pos;
            } else {
                out.append(text.substr(pos, length));
                pos += length;
            }
            continue;
        }
        switch (byte) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (byte < 0x20U) {
                    out += "\\u00";
                    out.push_back(kHex[(byte >> 4U) & 0x0FU]);
                    out.push_back(kHex[byte & 0x0FU]);
                } else {
                    out.push_back(static_cast<char>(byte));
                }
                break;
        }
        ++pos;
    }
    return out;
}

std::string format_number(double value) {
    if (!std::isfinite(value)) {
        return "null";
    }
    std::array<char, 64> buffer{};
    const auto [ptr, ec] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    if (ec != std::errc{}) {
        return "null";
    }
    return std::string(buffer.data(), ptr);
}

JsonWriter::JsonWriter(std::ostream& out, int indent)
    : out_(out), indent_(indent < 0 ? 0 : indent) {}

void JsonWriter::newline_and_indent() {
    if (indent_ == 0) {
        return;
    }
    out_ << '\n';
    const std::size_t spaces = stack_.size() * static_cast<std::size_t>(indent_);
    for (std::size_t i = 0; i < spaces; ++i) {
        out_ << ' ';
    }
}

void JsonWriter::before_value() {
    if (stack_.empty()) {
        if (root_done_) {
            throw std::logic_error("JsonWriter: ya se escribió el valor raíz");
        }
        root_done_ = true;
        return;
    }
    Frame& frame = stack_.back();
    if (frame.context == Context::Object) {
        if (!frame.awaiting_value) {
            throw std::logic_error(
                "JsonWriter: dentro de un objeto se requiere key() antes del valor");
        }
        frame.awaiting_value = false;
        return;
    }
    if (frame.has_items) {
        out_ << ',';
    }
    frame.has_items = true;
    newline_and_indent();
}

void JsonWriter::after_close(Context expected) {
    if (stack_.empty() || stack_.back().context != expected) {
        throw std::logic_error("JsonWriter: cierre que no corresponde al contenedor abierto");
    }
    if (stack_.back().awaiting_value) {
        throw std::logic_error("JsonWriter: clave sin valor antes del cierre del objeto");
    }
    const bool had_items = stack_.back().has_items;
    stack_.pop_back();
    if (had_items) {
        newline_and_indent();
    }
}

JsonWriter& JsonWriter::begin_object() {
    before_value();
    out_ << '{';
    stack_.push_back(Frame{Context::Object});
    return *this;
}

JsonWriter& JsonWriter::end_object() {
    after_close(Context::Object);
    out_ << '}';
    return *this;
}

JsonWriter& JsonWriter::begin_array() {
    before_value();
    out_ << '[';
    stack_.push_back(Frame{Context::Array});
    return *this;
}

JsonWriter& JsonWriter::end_array() {
    after_close(Context::Array);
    out_ << ']';
    return *this;
}

JsonWriter& JsonWriter::key(std::string_view name) {
    if (stack_.empty() || stack_.back().context != Context::Object) {
        throw std::logic_error("JsonWriter: key() solo es válido dentro de un objeto");
    }
    Frame& frame = stack_.back();
    if (frame.awaiting_value) {
        throw std::logic_error("JsonWriter: dos claves seguidas sin valor");
    }
    if (frame.has_items) {
        out_ << ',';
    }
    frame.has_items = true;
    newline_and_indent();
    out_ << '"' << escape(name) << "\":";
    if (indent_ > 0) {
        out_ << ' ';
    }
    frame.awaiting_value = true;
    return *this;
}

JsonWriter& JsonWriter::null() {
    before_value();
    out_ << "null";
    return *this;
}

JsonWriter& JsonWriter::boolean(bool flag) {
    before_value();
    out_ << (flag ? "true" : "false");
    return *this;
}

JsonWriter& JsonWriter::integer(std::int64_t whole) {
    before_value();
    std::array<char, 32> buffer{};
    const auto [ptr, ec] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), whole);
    (void)ec;  // 32 bytes siempre alcanzan para un int64
    out_.write(buffer.data(), ptr - buffer.data());
    return *this;
}

JsonWriter& JsonWriter::number(double real) {
    before_value();
    out_ << format_number(real);
    return *this;
}

JsonWriter& JsonWriter::string(std::string_view text) {
    before_value();
    out_ << '"' << escape(text) << '"';
    return *this;
}

JsonWriter& JsonWriter::value(const Value& item) {
    switch (item.type()) {
        case Value::Type::Null: return null();
        case Value::Type::Bool: return boolean(item.as_bool());
        case Value::Type::Integer: return integer(item.as_integer());
        case Value::Type::Real: return number(item.as_real());
        case Value::Type::String: return string(item.as_string());
        case Value::Type::Array:
            begin_array();
            for (const Value& element : item.as_array()) {
                value(element);
            }
            return end_array();
        case Value::Type::Object:
            begin_object();
            for (const Member& member : item.as_object()) {
                key(member.key);
                value(member.value);
            }
            return end_object();
    }
    return *this;
}

std::string to_string(const Value& value, int indent) {
    std::ostringstream out;
    JsonWriter writer(out, indent);
    writer.value(value);
    return out.str();
}

}  // namespace urban::core::json
