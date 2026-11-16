#pragma once

// Escritor JSON propio (sin dependencias) y un valor JSON mínimo.
//
// - JsonWriter escribe por streaming a un std::ostream con validación de
//   estructura (claves solo dentro de objetos, cierres balanceados). Un uso
//   incorrecto es un error de programación: lanza std::logic_error.
// - json::Value es un árbol pequeño para que los módulos describan su solución
//   (ruta, aristas del MST, asignaciones...) sin conocer el formato de salida.
//   Los objetos conservan el orden de inserción.
// - Cadenas: se escapan '"', '\\' y los controles U+0000..U+001F. Los bytes que
//   no forman UTF-8 válido se reemplazan por U+FFFD para que la salida sea
//   siempre JSON válido.
// - Números: enteros de 64 bits exactos; reales con la representación más corta
//   que conserva el valor (std::to_chars). NaN e infinito se escriben como null.

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <ostream>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

namespace urban::core::json {

class Value;
struct Member;

using Array = std::vector<Value>;
using Object = std::vector<Member>;

class Value {
public:
    enum class Type { Null, Bool, Integer, Real, String, Array, Object };

    Value() noexcept : data_(nullptr) {}
    Value(std::nullptr_t) noexcept : data_(nullptr) {}
    Value(bool b) noexcept : data_(b) {}

    template <typename I,
              std::enable_if_t<std::is_integral_v<I> && !std::is_same_v<I, bool>, int> = 0>
    Value(I number) noexcept : data_(from_integral(number)) {}

    template <typename F, std::enable_if_t<std::is_floating_point_v<F>, int> = 0>
    Value(F number) noexcept : data_(static_cast<double>(number)) {}

    Value(const char* text) : data_(std::string(text)) {}
    Value(std::string text) : data_(std::move(text)) {}
    Value(std::string_view text) : data_(std::string(text)) {}
    Value(Array items) : data_(std::move(items)) {}
    Value(Object members) : data_(std::move(members)) {}

    Type type() const noexcept { return static_cast<Type>(data_.index()); }
    bool is_null() const noexcept { return type() == Type::Null; }

    // Accesores: lanzan std::bad_variant_access si el tipo no coincide.
    bool as_bool() const { return std::get<bool>(data_); }
    std::int64_t as_integer() const { return std::get<std::int64_t>(data_); }
    double as_real() const { return std::get<double>(data_); }
    const std::string& as_string() const { return std::get<std::string>(data_); }
    const Array& as_array() const { return std::get<Array>(data_); }
    Array& as_array() { return std::get<Array>(data_); }
    const Object& as_object() const { return std::get<Object>(data_); }
    Object& as_object() { return std::get<Object>(data_); }

    // Para objetos: inserta o reemplaza la clave (conserva la posición original).
    Value& set(std::string key, Value value);
    // Para objetos: busca una clave; nullptr si no existe.
    const Value* find(std::string_view key) const;
    // Para arreglos: agrega al final.
    void push_back(Value value);

private:
    template <typename I>
    static std::variant<std::nullptr_t, bool, std::int64_t, double, std::string, Array, Object>
    from_integral(I number) noexcept {
        if constexpr (std::is_unsigned_v<I> && sizeof(I) >= sizeof(std::int64_t)) {
            if (number > static_cast<I>(std::numeric_limits<std::int64_t>::max())) {
                return static_cast<double>(number);
            }
        }
        return static_cast<std::int64_t>(number);
    }

    std::variant<std::nullptr_t, bool, std::int64_t, double, std::string, Array, Object> data_;
};

struct Member {
    std::string key;
    Value value;
};

// Fábricas cómodas: json::object({{"a", 1}, {"b", "x"}}), json::array({1, 2}).
Value object(std::initializer_list<Member> members = {});
Value array(std::initializer_list<Value> items = {});

class JsonWriter {
public:
    // indent = 0 produce JSON compacto en una línea.
    explicit JsonWriter(std::ostream& out, int indent = 2);

    JsonWriter& begin_object();
    JsonWriter& end_object();
    JsonWriter& begin_array();
    JsonWriter& end_array();
    JsonWriter& key(std::string_view name);

    JsonWriter& null();
    JsonWriter& boolean(bool flag);
    JsonWriter& integer(std::int64_t whole);
    JsonWriter& number(double real);
    JsonWriter& string(std::string_view text);
    JsonWriter& value(const Value& item);

    // true cuando ya se escribió un valor raíz completo.
    bool complete() const noexcept { return root_done_ && stack_.empty(); }

private:
    enum class Context { Object, Array };
    struct Frame {
        Context context;
        bool has_items = false;
        bool awaiting_value = false;  // en objetos: ya se escribió la clave
    };

    void before_value();
    void after_close(Context expected);
    void newline_and_indent();

    std::ostream& out_;
    int indent_;
    std::vector<Frame> stack_;
    bool root_done_ = false;
};

// Contenido escapado (sin las comillas externas).
std::string escape(std::string_view text);

// Serializa un valor completo.
std::string to_string(const Value& value, int indent = 2);

// Representación JSON de un real (más corta que conserva el valor; "null" si no es finito).
std::string format_number(double value);

}  // namespace urban::core::json
