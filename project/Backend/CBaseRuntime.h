#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace cbase
{
namespace detail
{
inline int CheckedSize(std::size_t size, const char* message)
{
    if (size > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        throw std::length_error(message);
    }
    return static_cast<int>(size);
}

struct VectorStorage
{
    struct Value
    {
        bool isString = false;
        std::vector<int> integers;
        std::vector<std::string> strings;
    };

    static std::vector<Value>& Values()
    {
        static std::vector<Value> values;
        return values;
    }

    static Value& Get(int handle)
    {
        auto& values = Values();
        if (handle < 0 || static_cast<std::size_t>(handle) >= values.size())
        {
            throw std::out_of_range("CBase vector handle is invalid");
        }
        return values[static_cast<std::size_t>(handle)];
    }

    static int Create(bool isString)
    {
        auto& values = Values();
        const int handle = CheckedSize(values.size(), "CBase vector handle limit reached");
        values.push_back(Value{});
        values.back().isString = isString;
        return handle;
    }
};

struct MapStorage
{
    struct Value
    {
        bool stringValues = false;
        std::unordered_map<std::string, int> integers;
        std::unordered_map<std::string, std::string> strings;
    };

    static std::vector<Value>& Values()
    {
        static std::vector<Value> values;
        return values;
    }

    static Value& Get(int handle)
    {
        auto& values = Values();
        if (handle < 0 || static_cast<std::size_t>(handle) >= values.size())
        {
            throw std::out_of_range("CBase map handle is invalid");
        }
        return values[static_cast<std::size_t>(handle)];
    }

    static int Create(bool stringValues)
    {
        auto& values = Values();
        const int handle = CheckedSize(values.size(), "CBase map handle limit reached");
        values.push_back(Value{});
        values.back().stringValues = stringValues;
        return handle;
    }
};

inline int CheckedIndex(int index, std::size_t size, bool allowEnd, const char* message)
{
    if (index < 0 || static_cast<std::size_t>(index) > size ||
        (!allowEnd && static_cast<std::size_t>(index) == size))
    {
        throw std::out_of_range(message);
    }
    return index;
}

template <typename Number>
Number ParseNumber(const std::string& value, const char* type)
{
    std::istringstream input(value);
    Number result{};
    if (!(input >> result))
    {
        throw std::invalid_argument(std::string("Invalid ") + type + " input");
    }
    input >> std::ws;
    if (!input.eof())
    {
        throw std::invalid_argument(std::string("Invalid ") + type + " input");
    }
    return result;
}

inline std::chrono::steady_clock::time_point& ProgramStart()
{
    static auto start = std::chrono::steady_clock::now();
    return start;
}

inline std::mt19937& RandomEngine()
{
    static std::mt19937 engine(std::random_device{}());
    return engine;
}
}

namespace io
{
template <typename... Values>
void print(Values&&... values)
{
    (std::cout << ... << std::forward<Values>(values));
}

template <typename... Values>
void println(Values&&... values)
{
    print(std::forward<Values>(values)...);
    std::cout << '\n';
}

template <typename... Values>
void eprint(Values&&... values)
{
    (std::cerr << ... << std::forward<Values>(values));
}

template <typename... Values>
void eprintln(Values&&... values)
{
    eprint(std::forward<Values>(values)...);
    std::cerr << '\n';
}
}

namespace input
{
inline std::string input()
{
    std::string value;
    if (!std::getline(std::cin, value))
    {
        throw std::runtime_error("Failed to read input");
    }
    return value;
}

inline int input_int()
{
    return detail::ParseNumber<int>(input(), "integer");
}

inline double input_float()
{
    return detail::ParseNumber<double>(input(), "floating-point");
}
}

namespace vector
{
inline int create_int()
{
    return detail::VectorStorage::Create(false);
}

inline int create_string()
{
    return detail::VectorStorage::Create(true);
}

inline void push(int handle, int value)
{
    auto& vector = detail::VectorStorage::Get(handle);
    if (vector.isString)
    {
        throw std::invalid_argument("CBase vector contains strings");
    }
    vector.integers.push_back(value);
}

inline void push(int handle, const std::string& value)
{
    auto& vector = detail::VectorStorage::Get(handle);
    if (!vector.isString)
    {
        throw std::invalid_argument("CBase vector contains integers");
    }
    vector.strings.push_back(value);
}

inline int pop_int(int handle)
{
    auto& vector = detail::VectorStorage::Get(handle);
    if (vector.isString)
    {
        throw std::invalid_argument("CBase vector contains strings");
    }
    if (vector.integers.empty())
    {
        throw std::out_of_range("Cannot pop an empty CBase vector");
    }
    const int value = vector.integers.back();
    vector.integers.pop_back();
    return value;
}

inline std::string pop_string(int handle)
{
    auto& vector = detail::VectorStorage::Get(handle);
    if (!vector.isString)
    {
        throw std::invalid_argument("CBase vector contains integers");
    }
    if (vector.strings.empty())
    {
        throw std::out_of_range("Cannot pop an empty CBase vector");
    }
    std::string value = std::move(vector.strings.back());
    vector.strings.pop_back();
    return value;
}

inline void clear(int handle)
{
    auto& vector = detail::VectorStorage::Get(handle);
    if (vector.isString)
    {
        vector.strings.clear();
    }
    else
    {
        vector.integers.clear();
    }
}

inline int size(int handle)
{
    const auto& vector = detail::VectorStorage::Get(handle);
    return detail::CheckedSize(vector.isString ? vector.strings.size() : vector.integers.size(),
                               "CBase vector is too large");
}

inline bool empty(int handle)
{
    const auto& vector = detail::VectorStorage::Get(handle);
    return vector.isString ? vector.strings.empty() : vector.integers.empty();
}

inline void insert(int handle, int index, int value)
{
    auto& vector = detail::VectorStorage::Get(handle);
    if (vector.isString)
    {
        throw std::invalid_argument("CBase vector contains strings");
    }
    const std::size_t position = static_cast<std::size_t>(
        detail::CheckedIndex(index, vector.integers.size(), true, "CBase vector index is invalid"));
    vector.integers.insert(vector.integers.begin() + position, value);
}

inline void insert(int handle, int index, const std::string& value)
{
    auto& vector = detail::VectorStorage::Get(handle);
    if (!vector.isString)
    {
        throw std::invalid_argument("CBase vector contains integers");
    }
    const std::size_t position = static_cast<std::size_t>(
        detail::CheckedIndex(index, vector.strings.size(), true, "CBase vector index is invalid"));
    vector.strings.insert(vector.strings.begin() + position, value);
}

inline void remove(int handle, int index)
{
    auto& vector = detail::VectorStorage::Get(handle);
    if (vector.isString)
    {
        const std::size_t position = static_cast<std::size_t>(
            detail::CheckedIndex(index, vector.strings.size(), false, "CBase vector index is invalid"));
        vector.strings.erase(vector.strings.begin() + position);
    }
    else
    {
        const std::size_t position = static_cast<std::size_t>(
            detail::CheckedIndex(index, vector.integers.size(), false, "CBase vector index is invalid"));
        vector.integers.erase(vector.integers.begin() + position);
    }
}

inline int get_int(int handle, int index)
{
    auto& vector = detail::VectorStorage::Get(handle);
    if (vector.isString)
    {
        throw std::invalid_argument("CBase vector contains strings");
    }
    if (index < 0)
    {
        throw std::out_of_range("CBase vector index is negative");
    }
    return vector.integers.at(static_cast<std::size_t>(index));
}

inline std::string get_string(int handle, int index)
{
    auto& vector = detail::VectorStorage::Get(handle);
    if (!vector.isString)
    {
        throw std::invalid_argument("CBase vector contains integers");
    }
    if (index < 0)
    {
        throw std::out_of_range("CBase vector index is negative");
    }
    return vector.strings.at(static_cast<std::size_t>(index));
}
}

namespace map
{
inline int create_string_int()
{
    return detail::MapStorage::Create(false);
}

inline int create_string_string()
{
    return detail::MapStorage::Create(true);
}

inline bool insert(int handle, const std::string& key, int value)
{
    auto& map = detail::MapStorage::Get(handle);
    if (map.stringValues)
    {
        throw std::invalid_argument("CBase map stores strings");
    }
    return map.integers.emplace(key, value).second;
}

inline bool insert(int handle, const std::string& key, const std::string& value)
{
    auto& map = detail::MapStorage::Get(handle);
    if (!map.stringValues)
    {
        throw std::invalid_argument("CBase map stores integers");
    }
    return map.strings.emplace(key, value).second;
}

inline bool remove(int handle, const std::string& key)
{
    auto& map = detail::MapStorage::Get(handle);
    return map.stringValues ? map.strings.erase(key) != 0 : map.integers.erase(key) != 0;
}

inline bool contains(int handle, const std::string& key)
{
    auto& map = detail::MapStorage::Get(handle);
    return map.stringValues ? map.strings.find(key) != map.strings.end()
                            : map.integers.find(key) != map.integers.end();
}

inline int get_int(int handle, const std::string& key)
{
    auto& map = detail::MapStorage::Get(handle);
    if (map.stringValues)
    {
        throw std::invalid_argument("CBase map stores strings");
    }
    const auto found = map.integers.find(key);
    if (found == map.integers.end())
    {
        throw std::out_of_range("CBase map key was not found");
    }
    return found->second;
}

inline std::string get_string(int handle, const std::string& key)
{
    auto& map = detail::MapStorage::Get(handle);
    if (!map.stringValues)
    {
        throw std::invalid_argument("CBase map stores integers");
    }
    const auto found = map.strings.find(key);
    if (found == map.strings.end())
    {
        throw std::out_of_range("CBase map key was not found");
    }
    return found->second;
}

inline void set(int handle, const std::string& key, int value)
{
    auto& map = detail::MapStorage::Get(handle);
    if (map.stringValues)
    {
        throw std::invalid_argument("CBase map stores strings");
    }
    map.integers[key] = value;
}

inline void set(int handle, const std::string& key, const std::string& value)
{
    auto& map = detail::MapStorage::Get(handle);
    if (!map.stringValues)
    {
        throw std::invalid_argument("CBase map stores integers");
    }
    map.strings[key] = value;
}

inline int size(int handle)
{
    const auto& map = detail::MapStorage::Get(handle);
    return detail::CheckedSize(map.stringValues ? map.strings.size() : map.integers.size(),
                               "CBase map is too large");
}
}

namespace string
{
inline int length(const std::string& value)
{
    return detail::CheckedSize(value.size(), "CBase string is too large");
}

inline std::string substr(const std::string& value, int start, int count)
{
    if (start < 0 || count < 0)
    {
        throw std::out_of_range("CBase string range is negative");
    }
    const std::size_t offset = static_cast<std::size_t>(start);
    const std::size_t length = static_cast<std::size_t>(count);
    if (offset > value.size() || length > value.size() - offset)
    {
        throw std::out_of_range("CBase string range is invalid");
    }
    return value.substr(offset, length);
}

inline int find(const std::string& value, const std::string& needle)
{
    const std::size_t position = value.find(needle);
    if (position == std::string::npos)
    {
        return -1;
    }
    return detail::CheckedSize(position, "CBase string index is too large");
}

inline std::string replace(const std::string& value,
                           const std::string& oldValue,
                           const std::string& newValue)
{
    if (oldValue.empty())
    {
        throw std::invalid_argument("CBase string replace search cannot be empty");
    }
    std::string result = value;
    std::size_t position = 0;
    while ((position = result.find(oldValue, position)) != std::string::npos)
    {
        result.replace(position, oldValue.size(), newValue);
        position += newValue.size();
    }
    return result;
}

inline int split(const std::string& value, const std::string& delimiter)
{
    if (delimiter.empty())
    {
        throw std::invalid_argument("CBase string split delimiter cannot be empty");
    }
    const int result = vector::create_string();
    std::size_t start = 0;
    std::size_t position = 0;
    while ((position = value.find(delimiter, start)) != std::string::npos)
    {
        vector::push(result, value.substr(start, position - start));
        start = position + delimiter.size();
    }
    vector::push(result, value.substr(start));
    return result;
}

inline std::string append(const std::string& value, const std::string& suffix)
{
    return value + suffix;
}

inline int compare(const std::string& left, const std::string& right)
{
    const int result = left.compare(right);
    return result < 0 ? -1 : result > 0 ? 1 : 0;
}
}

namespace fs
{
inline std::string read_file(const std::string& filePath)
{
    std::ifstream file(filePath, std::ios::binary);
    if (!file)
    {
        throw std::runtime_error("Cannot open file for reading: " + filePath);
    }
    const std::string contents((std::istreambuf_iterator<char>(file)),
                               std::istreambuf_iterator<char>());
    if (file.bad())
    {
        throw std::runtime_error("Failed to read file: " + filePath);
    }
    return contents;
}

inline void write_file(const std::string& filePath, const std::string& contents)
{
    std::ofstream file(filePath, std::ios::binary | std::ios::trunc);
    if (!file)
    {
        throw std::runtime_error("Cannot open file for writing: " + filePath);
    }
    file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    if (!file)
    {
        throw std::runtime_error("Failed to write file: " + filePath);
    }
}

inline void append_file(const std::string& filePath, const std::string& contents)
{
    std::ofstream file(filePath, std::ios::binary | std::ios::app);
    if (!file)
    {
        throw std::runtime_error("Cannot open file for appending: " + filePath);
    }
    file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    if (!file)
    {
        throw std::runtime_error("Failed to append file: " + filePath);
    }
}

inline bool exists(const std::string& filePath)
{
    std::error_code error;
    const bool found = std::filesystem::exists(filePath, error);
    if (error)
    {
        throw std::filesystem::filesystem_error("Cannot check path", filePath, error);
    }
    return found;
}

inline bool delete_file(const std::string& filePath)
{
    std::error_code error;
    const bool found = std::filesystem::exists(filePath, error);
    if (error)
    {
        throw std::filesystem::filesystem_error("Cannot check path before deleting", filePath,
                                                error);
    }
    if (!found)
    {
        return false;
    }
    if (!std::filesystem::is_regular_file(filePath, error))
    {
        if (error)
        {
            throw std::filesystem::filesystem_error("Cannot inspect path before deleting",
                                                    filePath, error);
        }
        throw std::invalid_argument("CBase delete_file requires a regular file");
    }
    const bool removed = std::filesystem::remove(filePath, error);
    if (error)
    {
        throw std::filesystem::filesystem_error("Cannot delete file", filePath, error);
    }
    return removed;
}
}

namespace path
{
inline std::string join(const std::string& left, const std::string& right)
{
    return (std::filesystem::path(left) / std::filesystem::path(right)).string();
}

inline std::string filename(const std::string& value)
{
    return std::filesystem::path(value).filename().string();
}

inline std::string extension(const std::string& value)
{
    return std::filesystem::path(value).extension().string();
}

inline std::string parent(const std::string& value)
{
    return std::filesystem::path(value).parent_path().string();
}
}

namespace time
{
inline double now()
{
    const auto elapsed = std::chrono::system_clock::now().time_since_epoch();
    return std::chrono::duration<double>(elapsed).count();
}

inline double elapsed()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() -
                                         detail::ProgramStart()).count();
}
}

namespace random
{
inline int integer(int minimum, int maximum)
{
    if (minimum > maximum)
    {
        throw std::invalid_argument("Random integer range is invalid");
    }
    return std::uniform_int_distribution<int>(minimum, maximum)(detail::RandomEngine());
}

inline double floating(double minimum, double maximum)
{
    if (!(minimum <= maximum))
    {
        throw std::invalid_argument("Random floating-point range is invalid");
    }
    return std::uniform_real_distribution<double>(minimum, maximum)(detail::RandomEngine());
}
}

namespace math
{
inline int abs(int value)
{
    if (value == std::numeric_limits<int>::min())
    {
        throw std::overflow_error("Integer absolute value is out of range");
    }
    return std::abs(value);
}

inline double abs(double value)
{
    return std::abs(value);
}

inline double sqrt(double value)
{
    return std::sqrt(value);
}

inline double pow(double base, double exponent)
{
    return std::pow(base, exponent);
}

inline int min(int left, int right)
{
    return std::min(left, right);
}

inline double min(double left, double right)
{
    return std::min(left, right);
}

inline int max(int left, int right)
{
    return std::max(left, right);
}

inline double max(double left, double right)
{
    return std::max(left, right);
}

inline double sin(double value)
{
    return std::sin(value);
}

inline double cos(double value)
{
    return std::cos(value);
}

inline double tan(double value)
{
    return std::tan(value);
}

inline double log(double value)
{
    return std::log(value);
}

inline double floor(double value)
{
    return std::floor(value);
}

inline double ceil(double value)
{
    return std::ceil(value);
}
}
}
