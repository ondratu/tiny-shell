#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace tiny::dbus {

//! A file descriptor that came over the bus, closed with the last owner
class Descriptor {
  public:
    //! Takes `fd` over and makes it close-on-exec: the programs that the shell
    //! starts must not keep it open
    explicit Descriptor(int fd);
    ~Descriptor();

    Descriptor(const Descriptor&) = delete;
    Descriptor& operator=(const Descriptor&) = delete;

    int get() const { return fd; }

  private:
    int fd;
};

/**
 * @short A value of D-Bus: what a message carries.
 *
 * The type is the type code of the D-Bus specification: `y b n q i u x t d`
 * the numbers, `s o g` the strings, `h` a file descriptor, `a` an array,
 * `(` a structure, `{` an entry of a dictionary and `v` a variant. A value
 * made without a type is invalid (code 0): what a reader gets for something
 * that is not there. The readers never fail, a value of another type gives
 * the fallback or nothing, so what a program sends is read without checks at
 * every step.
 *
 * An array of bytes (`ay`, the pixels of an icon) is kept as one string and
 * not as a value for every byte. A value does not change after it is made, so
 * the copies of a container share what is inside.
 */
class Value {
  public:
    Value() = default;

    static Value boolean(bool value);
    static Value byte(uint8_t value);
    static Value int16(int16_t value);
    static Value uint16(uint16_t value);
    static Value int32(int32_t value);
    static Value uint32(uint32_t value);
    static Value int64(int64_t value);
    static Value uint64(uint64_t value);
    static Value real(double value);
    static Value string(std::string value);
    static Value object_path(std::string value);
    static Value signature_of(std::string value); //!< the type `g`
    static Value descriptor(std::shared_ptr<const Descriptor> value);

    //! `ay`
    static Value bytes(std::string data);
    //! An array of values of the type `element` (also when it is empty)
    static Value array(std::string element, std::vector<Value> items);
    static Value strings(const std::vector<std::string>& items); //!< `as`
    static Value structure(std::vector<Value> members);
    static Value entry(Value key, Value value);
    static Value variant(Value value);
    //! `a{sv}`: the values are put into variants
    static Value dictionary(std::vector<std::pair<std::string, Value>> items);

    //! The type code, 0 for an invalid value
    char type() const { return code; }

    bool valid() const { return code != 0; }

    //! The signature of the type, "" for an invalid value
    std::string signature() const;

    //! The type of the items of an array, "" for other values
    const std::string& element() const;

    bool as_bool(bool fallback = false) const;

    //! Any of the integer types (a `t` above the range gives the fallback)
    long long as_int(long long fallback = 0) const;

    //! The number of an unsigned or non negative integer
    uint64_t as_uint(uint64_t fallback = 0) const;

    double as_real(double fallback = 0) const;

    //! The text of `s`, `o` and `g`, "" for other types
    const std::string& as_string() const;

    //! The data of `ay`, "" for other types
    const std::string& as_bytes() const;

    //! The descriptor of `h`, null for other types
    std::shared_ptr<const Descriptor> as_descriptor() const { return handle; }

    //! The items of an array (not of `ay`) or the members of a structure or
    //! an entry; the value of a variant is its only item
    const std::vector<Value>& items() const;

    //! The value itself, or the one that is inside of variants
    const Value& unwrapped() const;

    //! The item at `index` (see `items()`), unwrapped; invalid when there is
    //! none
    const Value& at(size_t index) const;

    //! The value of the key of a dictionary with string keys, unwrapped;
    //! invalid when this is no dictionary or has not the key
    const Value& lookup(const std::string& key) const;

  private:
    static Value number(char code, uint64_t value);
    static Value text_of(char code, std::string value);
    static Value container(char code, std::vector<Value> items);

    char code = 0;
    uint64_t integer = 0;
    double fraction = 0;
    std::string text; //!< a string, or the data of `ay`
    std::string item_type;
    //! Of the containers, null for other values
    std::shared_ptr<const std::vector<Value>> children;
    std::shared_ptr<const Descriptor> handle;
};

} // namespace tiny::dbus
