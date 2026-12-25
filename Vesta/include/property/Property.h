#pragma once

#include <property/PropertyUtil.h>

#include <map>
#include <string>
#include <vector>
#include <variant>
#include <functional>
#include <unordered_set>
#include <type_traits>

template <typename>
inline constexpr bool always_false_v = false;

enum class PropertyType { Bool, Char, Int, Float, Double, String, Color3, Color4, Vec2, Vec3, Vec4, Mat3, Mat4, Enum };

template<typename T>
struct PropertyRange {
    T min;
    T max;
    T step;
};

// int, float, double can have ranges
using RangeVariant = 
    std::variant <std::monostate, PropertyRange<int>, PropertyRange<float>, PropertyRange<double>>;

struct Property {
    std::string name;
    PropertyType type;
    std::function<void()> callback;
    std::vector<const char*> enumValues;
    void* ptr;
    RangeVariant range;

    bool hasRange() const noexcept {
        return !std::holds_alternative<std::monostate>(range);
    }
};

struct PropertyHash {
    size_t operator()(const Property& p) const {
        return std::hash<std::string>()(p.name) ^
            (std::hash<int>()(static_cast<int>(p.type)) << 1);
    }
};

struct PropertyEqual {
    bool operator()(const Property& a, const Property& b) const {
        return a.name == b.name && a.type == b.type;
    }
};

struct PropertyGroup {
    std::string name;
    std::map<unsigned int, Property> properties;
    std::unordered_set<Property, PropertyHash, PropertyEqual> seen;

    unsigned int nextPropIdx = 0;

    void reset() {
        properties.clear();
        seen.clear();
        nextPropIdx = 0;
    }
};

class PropertyHolder {
public:
    // Enum overload
    void registerProperty(const std::string& name, PropertyType type, void* ptr, std::vector<const char*> enumValues,
        std::function<void()> callback = nullptr, unsigned int groupID = 0, const std::string& groupName = "defaultGroup", Property prop = {}) {
        
        prop.enumValues = std::move(enumValues);
        registerProperty(name, type, ptr, callback, groupID, groupName, std::move(prop));
    }

    // Ranged overload
    template<typename T>
    void registerProperty(const std::string& name, T min, T max, T step, void* ptr, std::function<void()> callback = nullptr,
        unsigned int groupID = 0, const std::string& groupName = "defaultGroup", Property prop = {}) {

        constexpr PropertyType type = []() constexpr -> PropertyType {
            if constexpr (std::is_same_v<T, int>) {
                return PropertyType::Int;
            }
            else if constexpr (std::is_same_v<T, float>) {
                return PropertyType::Float;
            }
            else if constexpr (std::is_same_v<T, double>) {
                return PropertyType::Double;
            }
            else {
                static_assert(always_false_v<T>, "Property range not supported for this type");
            }
        }();

        prop.range = PropertyRange<T>{ min, max, step };
        
        registerProperty(name, type, ptr, callback, groupID, groupName, std::move(prop));
    }

    void registerProperty(const std::string& name, PropertyType type, void* ptr, std::function<void()> callback = nullptr,
        unsigned int groupID = 0, const std::string& groupName = "defaultGroup", Property prop = {}) {
        if (groupID >= m_PropertyGroups.size())
            m_PropertyGroups.resize(groupID + 1);

        PropertyGroup& group = m_PropertyGroups[groupID];
        if (group.name.empty())
            group.name = camelToWords(groupName);

        std::string propName = camelToWords(name);

        prop.name = propName;
        prop.type = type;
        prop.callback = callback;
        prop.ptr = ptr;

        if (group.seen.count(prop)) return;

        group.properties[group.nextPropIdx++] = prop;
        group.seen.insert(prop);
    }

    std::map<unsigned int, Property>& getProperties(unsigned int groupID = 0) {
        static std::map<unsigned int, Property> empty;
        if (groupID < m_PropertyGroups.size()) return m_PropertyGroups[groupID].properties;
        return empty;
    }
    const std::map<unsigned int, Property>& getProperties(unsigned int groupID = 0) const {
        static const std::map<unsigned int, Property> empty;
        if (groupID < m_PropertyGroups.size()) return m_PropertyGroups[groupID].properties;
        return empty;
    }
    std::vector<PropertyGroup>& getPropertyGroups() { return m_PropertyGroups; }
    const std::vector<PropertyGroup>& getPropertyGroups() const { return m_PropertyGroups; }

protected:
    std::vector<PropertyGroup> m_PropertyGroups;
};