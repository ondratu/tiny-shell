#pragma once

#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace tiny::demo {

/**
 * @short A value of JSON, what the replies and the events of tiny-demo carry.
 *
 * It is only built and written, nothing is read back. The keys of an object
 * stay in the order in which they were set.
 */
// an object and an array hold values of their own class
// NOLINTBEGIN(misc-no-recursion)
class Json {
  public:
    Json() = default; //!< null
    // a value of any of these types is a value of JSON, so they convert
    // cppcheck-suppress noExplicitConstructor
    Json(bool value): kind(Kind::Boolean), boolean(value) {}
    template <typename T, std::enable_if_t<std::is_integral_v<T> &&
                                                   !std::is_same_v<T, bool>,
                                           int> = 0>
    // cppcheck-suppress noExplicitConstructor
    Json(T value): kind(Kind::Number), number(static_cast<long long>(value))
    {}
    // cppcheck-suppress noExplicitConstructor
    Json(std::string value): kind(Kind::String), text(std::move(value)) {}
    // cppcheck-suppress noExplicitConstructor
    Json(const char* value): Json(std::string(value)) {}

    static Json object() { return Json(Kind::Object); }
    static Json array() { return Json(Kind::Array); }
    static Json strings(const std::vector<std::string>& items);

    //! Set a key of an object; a key that is there gets the new value
    Json& set(const std::string& key, Json value);
    //! Append to an array
    Json& push(Json value);

    //! One line of JSON; bytes that are no UTF-8 become U+FFFD
    std::string dump() const;

  private:
    enum class Kind { Null, Boolean, Number, String, Array, Object };

    explicit Json(Kind kind_arg): kind(kind_arg) {}
    void write(std::string& out) const;

    Kind kind = Kind::Null;
    bool boolean = false;
    long long number = 0;
    std::string text;
    std::vector<std::string> keys; //!< of an object, one for every value
    std::vector<Json> values;      //!< of an array or an object
};
// NOLINTEND(misc-no-recursion)

//! `text` as a string of JSON, with the quotes
std::string json_string(std::string_view text);

} // namespace tiny::demo
