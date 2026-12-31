#pragma once
#include <cstring>
#include <map>
#include <vector>
namespace esphome {
inline std::map<unsigned,std::vector<unsigned char>> records;
inline int setting_writes{},sync_count{};inline bool save_fail{},sync_fail{};
template<class T> struct Pref {unsigned key;bool load(T *v){auto it=records.find(key);if(it==records.end()||it->second.size()!=sizeof(T))return false;std::memcpy(v,it->second.data(),sizeof(T));return true;}bool save(const T *v){if(save_fail)return false;const auto *p=reinterpret_cast<const unsigned char*>(v);records[key]={p,p+sizeof(T)};++setting_writes;return true;}};
struct Preferences {template<class T> Pref<T> make_preference(unsigned key,bool){return {key};}bool sync(){++sync_count;return !sync_fail;}};
inline Preferences preferences;inline Preferences *global_preferences=&preferences;
}
