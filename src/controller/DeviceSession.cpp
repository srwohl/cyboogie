#include "DeviceSession.hpp"

#include <tango/tango.h>

#include <algorithm>
#include <ctime>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

// DeviceTestSession destructor defined here where DeviceSession is complete.
#include "model/DeviceTestState.hpp"
namespace tango {
DeviceTestSession::~DeviceTestSession() = default;
}

namespace tango {

// ── Construction / destruction ────────────────────────────────────────────────

DeviceSession::DeviceSession(std::string device_name)
    : device_name_(std::move(device_name))
{
    proxy_ = new Tango::DeviceProxy(device_name_);
}

DeviceSession::~DeviceSession() {
    delete proxy_;
}

// ── Internal helpers ──────────────────────────────────────────────────────────

static std::string tango_error_str(const Tango::DevFailed& e) {
    if (e.errors.length() > 0) return std::string(e.errors[0].desc);
    return "Tango error";
}

static std::string quality_name(Tango::AttrQuality q) {
    switch (q) {
        case Tango::ATTR_VALID:    return "VALID";
        case Tango::ATTR_INVALID:  return "INVALID";
        case Tango::ATTR_ALARM:    return "ALARM";
        case Tango::ATTR_CHANGING: return "CHANGING";
        case Tango::ATTR_WARNING:  return "WARNING";
        default:                   return "UNKNOWN";
    }
}

static std::string state_str(Tango::DevState s) {
    switch (s) {
        case Tango::ON:      return "ON";      case Tango::OFF:     return "OFF";
        case Tango::CLOSE:   return "CLOSE";   case Tango::OPEN:    return "OPEN";
        case Tango::INSERT:  return "INSERT";  case Tango::EXTRACT: return "EXTRACT";
        case Tango::MOVING:  return "MOVING";  case Tango::STANDBY: return "STANDBY";
        case Tango::FAULT:   return "FAULT";   case Tango::INIT:    return "INIT";
        case Tango::RUNNING: return "RUNNING"; case Tango::ALARM:   return "ALARM";
        case Tango::DISABLE: return "DISABLE"; default:             return "UNKNOWN";
    }
}

static Tango::DevState parse_state(const std::string& s) {
    if (s=="ON") return Tango::ON;       if (s=="OFF") return Tango::OFF;
    if (s=="CLOSE") return Tango::CLOSE; if (s=="OPEN") return Tango::OPEN;
    if (s=="INSERT") return Tango::INSERT; if (s=="EXTRACT") return Tango::EXTRACT;
    if (s=="MOVING") return Tango::MOVING; if (s=="STANDBY") return Tango::STANDBY;
    if (s=="FAULT") return Tango::FAULT;   if (s=="INIT") return Tango::INIT;
    if (s=="RUNNING") return Tango::RUNNING; if (s=="ALARM") return Tango::ALARM;
    if (s=="DISABLE") return Tango::DISABLE;
    return Tango::UNKNOWN;
}

static std::string format_timestamp(const Tango::TimeVal& tv) {
    time_t t = static_cast<time_t>(tv.tv_sec);
    char buf[32];
    struct tm tm_info{};
#ifdef _WIN32
    localtime_s(&tm_info, &t);
#else
    localtime_r(&t, &tm_info);
#endif
    strftime(buf, sizeof(buf), "%H:%M:%S", &tm_info);
    return buf;
}

template<typename T>
static std::string join_values(const std::vector<T>& v) {
    std::ostringstream oss;
    for (size_t i = 0; i < v.size(); ++i) { if (i) oss << ','; oss << v[i]; }
    return oss.str();
}

static std::string join_strings(const std::vector<std::string>& v) {
    std::ostringstream oss;
    for (size_t i = 0; i < v.size(); ++i) { if (i) oss << ','; oss << v[i]; }
    return oss.str();
}

template<typename T>
static std::string format_image(const std::vector<T>& v, int dim_x) {
    if (dim_x <= 0) return join_values(v);
    std::ostringstream oss;
    int dx = static_cast<int>(dim_x);
    for (size_t i = 0; i < v.size(); i += static_cast<size_t>(dx)) {
        oss << '[';
        for (int j = 0; j < dx && i + static_cast<size_t>(j) < v.size(); ++j) {
            if (j) oss << ',';
            oss << v[i + static_cast<size_t>(j)];
        }
        oss << ']';
    }
    return oss.str();
}

// Split a comma-separated line (simple, no quote handling needed here since these are
// already extracted from Tango — display only).
static std::vector<std::string> csv_split(const std::string& s) {
    std::vector<std::string> toks;
    std::istringstream ss(s);
    std::string tok;
    while (std::getline(ss, tok, ',')) {
        size_t a = tok.find_first_not_of(" \t");
        size_t b = tok.find_last_not_of(" \t");
        toks.push_back(a == std::string::npos ? "" : tok.substr(a, b - a + 1));
    }
    return toks;
}

// ── DeviceAttribute value extraction ──────────────────────────────────────────

static std::string extract_da_value(Tango::DeviceAttribute& da, const AttributeInfo& info) {
    if (da.get_quality() == Tango::ATTR_INVALID) return "INVALID";
    const AttrDataFormat fmt = info.data_format;
    const int dx = da.get_dim_x();
    try {
        switch (info.data_type) {
            case AttrDataType::DEV_BOOLEAN: {
                if (fmt == AttrDataFormat::SCALAR) { bool v; da >> v; return v ? "true" : "false"; }
                std::vector<bool> v; da >> v;
                std::vector<std::string> sv; for (bool b : v) sv.push_back(b?"true":"false");
                return fmt == AttrDataFormat::IMAGE ? format_image(sv, dx) : join_strings(sv);
            }
            case AttrDataType::DEV_UCHAR: {
                if (fmt == AttrDataFormat::SCALAR) { unsigned char v; da >> v; return std::to_string(static_cast<unsigned>(v)); }
                std::vector<unsigned char> v; da >> v;
                std::vector<unsigned> uv(v.begin(), v.end());
                return fmt == AttrDataFormat::IMAGE ? format_image(uv, dx) : join_values(uv);
            }
            case AttrDataType::DEV_SHORT: {
                if (fmt == AttrDataFormat::SCALAR) { short v; da >> v; return std::to_string(v); }
                std::vector<short> v; da >> v;
                return fmt == AttrDataFormat::IMAGE ? format_image(v, dx) : join_values(v);
            }
            case AttrDataType::DEV_USHORT: {
                if (fmt == AttrDataFormat::SCALAR) { unsigned short v; da >> v; return std::to_string(v); }
                std::vector<unsigned short> v; da >> v;
                return fmt == AttrDataFormat::IMAGE ? format_image(v, dx) : join_values(v);
            }
            case AttrDataType::DEV_LONG: {
                if (fmt == AttrDataFormat::SCALAR) { Tango::DevLong v; da >> v; return std::to_string(v); }
                std::vector<Tango::DevLong> v; da >> v;
                return fmt == AttrDataFormat::IMAGE ? format_image(v, dx) : join_values(v);
            }
            case AttrDataType::DEV_ULONG: {
                if (fmt == AttrDataFormat::SCALAR) { Tango::DevULong v; da >> v; return std::to_string(v); }
                std::vector<Tango::DevULong> v; da >> v;
                return fmt == AttrDataFormat::IMAGE ? format_image(v, dx) : join_values(v);
            }
            case AttrDataType::DEV_LONG64: {
                if (fmt == AttrDataFormat::SCALAR) { Tango::DevLong64 v; da >> v; return std::to_string(v); }
                std::vector<Tango::DevLong64> v; da >> v;
                return fmt == AttrDataFormat::IMAGE ? format_image(v, dx) : join_values(v);
            }
            case AttrDataType::DEV_ULONG64: {
                if (fmt == AttrDataFormat::SCALAR) { Tango::DevULong64 v; da >> v; return std::to_string(v); }
                std::vector<Tango::DevULong64> v; da >> v;
                return fmt == AttrDataFormat::IMAGE ? format_image(v, dx) : join_values(v);
            }
            case AttrDataType::DEV_FLOAT: {
                if (fmt == AttrDataFormat::SCALAR) { float v; da >> v; return std::to_string(v); }
                std::vector<float> v; da >> v;
                return fmt == AttrDataFormat::IMAGE ? format_image(v, dx) : join_values(v);
            }
            case AttrDataType::DEV_DOUBLE: {
                if (fmt == AttrDataFormat::SCALAR) { double v; da >> v; return std::to_string(v); }
                std::vector<double> v; da >> v;
                return fmt == AttrDataFormat::IMAGE ? format_image(v, dx) : join_values(v);
            }
            case AttrDataType::DEV_STRING: {
                if (fmt == AttrDataFormat::SCALAR) { std::string v; da >> v; return v; }
                std::vector<std::string> v; da >> v;
                return fmt == AttrDataFormat::IMAGE ? format_image(v, dx) : join_strings(v);
            }
            case AttrDataType::DEV_STATE: {
                if (fmt == AttrDataFormat::SCALAR) { Tango::DevState v; da >> v; return state_str(v); }
                std::vector<Tango::DevState> v; da >> v;
                std::vector<std::string> sv; for (auto s : v) sv.push_back(state_str(s));
                return fmt == AttrDataFormat::IMAGE ? format_image(sv, dx) : join_strings(sv);
            }
            case AttrDataType::DEV_ENUM: {
                short v; da >> v;
                if (v >= 0 && static_cast<size_t>(v) < info.enum_labels.size())
                    return info.enum_labels[static_cast<size_t>(v)];
                return std::to_string(v);
            }
            case AttrDataType::DEV_ENCODED: {
                Tango::DevEncoded v; da >> v;
                return std::string(v.encoded_format) + ": [" + std::to_string(v.encoded_data.length()) + " bytes]";
            }
            default: return "?";
        }
    } catch (...) { return "read error"; }
}

// ── DeviceAttribute write (scalar <<, vector insert) ─────────────────────────

static void insert_da(Tango::DeviceAttribute& da, const std::string& attr_name,
                       const std::string& value, const AttributeInfo& info) {
    da.set_name(attr_name);
    const auto fmt = info.data_format;

    if (fmt == AttrDataFormat::SCALAR) {
        switch (info.data_type) {
            case AttrDataType::DEV_BOOLEAN: { bool v = (value=="true"||value=="1"); da << v; return; }
            case AttrDataType::DEV_UCHAR: { auto v = static_cast<unsigned char>(std::stoul(value,nullptr,0)); da << v; return; }
            case AttrDataType::DEV_SHORT: { short v = static_cast<short>(std::stoi(value,nullptr,0)); da << v; return; }
            case AttrDataType::DEV_USHORT: { unsigned short v = static_cast<unsigned short>(std::stoul(value,nullptr,0)); da << v; return; }
            case AttrDataType::DEV_LONG: { Tango::DevLong v = static_cast<Tango::DevLong>(std::stol(value,nullptr,0)); da << v; return; }
            case AttrDataType::DEV_ULONG: { Tango::DevULong v = static_cast<Tango::DevULong>(std::stoul(value,nullptr,0)); da << v; return; }
            case AttrDataType::DEV_LONG64: { Tango::DevLong64 v = static_cast<Tango::DevLong64>(std::stoll(value,nullptr,0)); da << v; return; }
            case AttrDataType::DEV_ULONG64: { Tango::DevULong64 v = static_cast<Tango::DevULong64>(std::stoull(value,nullptr,0)); da << v; return; }
            case AttrDataType::DEV_FLOAT: { float v = std::stof(value); da << v; return; }
            case AttrDataType::DEV_DOUBLE: { double v = std::stod(value); da << v; return; }
            case AttrDataType::DEV_STRING: { std::string s = value; da << s; return; }
            case AttrDataType::DEV_STATE: { Tango::DevState v = parse_state(value); da << v; return; }
            case AttrDataType::DEV_ENUM: {
                short idx = 0;
                for (size_t i = 0; i < info.enum_labels.size(); ++i)
                    if (info.enum_labels[i] == value) { idx = static_cast<short>(i); break; }
                da << idx; return;
            }
            default: throw std::invalid_argument("unsupported attribute type for write");
        }
    }

    // SPECTRUM or IMAGE: parse CSV (image format is already flattened row-major)
    auto toks = csv_split(value);
    int n = static_cast<int>(toks.size());
    int dy = (fmt == AttrDataFormat::IMAGE && info.max_dim_x > 0) ?
              (n / info.max_dim_x) : 1;
    int dx_val = (fmt == AttrDataFormat::IMAGE && info.max_dim_x > 0) ?
              info.max_dim_x : n;

    switch (info.data_type) {
        case AttrDataType::DEV_SHORT: {
            std::vector<short> v; for (auto& t : toks) v.push_back(static_cast<short>(std::stoi(t,nullptr,0)));
            da.insert(v, dx_val, dy); return;
        }
        case AttrDataType::DEV_USHORT: {
            std::vector<unsigned short> v; for (auto& t : toks) v.push_back(static_cast<unsigned short>(std::stoul(t,nullptr,0)));
            da.insert(v, dx_val, dy); return;
        }
        case AttrDataType::DEV_LONG: {
            std::vector<Tango::DevLong> v; for (auto& t : toks) v.push_back(static_cast<Tango::DevLong>(std::stol(t,nullptr,0)));
            da.insert(v, dx_val, dy); return;
        }
        case AttrDataType::DEV_ULONG: {
            std::vector<Tango::DevULong> v; for (auto& t : toks) v.push_back(static_cast<Tango::DevULong>(std::stoul(t,nullptr,0)));
            da.insert(v, dx_val, dy); return;
        }
        case AttrDataType::DEV_LONG64: {
            std::vector<Tango::DevLong64> v; for (auto& t : toks) v.push_back(static_cast<Tango::DevLong64>(std::stoll(t,nullptr,0)));
            da.insert(v, dx_val, dy); return;
        }
        case AttrDataType::DEV_ULONG64: {
            std::vector<Tango::DevULong64> v; for (auto& t : toks) v.push_back(static_cast<Tango::DevULong64>(std::stoull(t,nullptr,0)));
            da.insert(v, dx_val, dy); return;
        }
        case AttrDataType::DEV_FLOAT: {
            std::vector<float> v; for (auto& t : toks) v.push_back(std::stof(t));
            da.insert(v, dx_val, dy); return;
        }
        case AttrDataType::DEV_DOUBLE: {
            std::vector<double> v; for (auto& t : toks) v.push_back(std::stod(t));
            da.insert(v, dx_val, dy); return;
        }
        case AttrDataType::DEV_STRING: {
            da.insert(toks, dx_val, dy); return;
        }
        case AttrDataType::DEV_UCHAR: {
            std::vector<unsigned char> v; for (auto& t : toks) v.push_back(static_cast<unsigned char>(std::stoul(t,nullptr,0)));
            da.insert(v, dx_val, dy); return;
        }
        default: throw std::invalid_argument("unsupported array type for write");
    }
}

// ── DeviceData insert / extract ───────────────────────────────────────────────

static void insert_dd(Tango::DeviceData& dd, const std::string& value, CmdArgType type) {
    switch (type) {
        case CmdArgType::DEV_BOOLEAN: { bool v = (value=="true"||value=="1"); dd << v; return; }
        // DEV_UCHAR: DeviceData has no scalar uchar; use unsigned short
        case CmdArgType::DEV_UCHAR: { unsigned short v = static_cast<unsigned short>(std::stoul(value,nullptr,0)); dd << v; return; }
        case CmdArgType::DEV_SHORT: { short v = static_cast<short>(std::stoi(value,nullptr,0)); dd << v; return; }
        case CmdArgType::DEV_USHORT: { unsigned short v = static_cast<unsigned short>(std::stoul(value,nullptr,0)); dd << v; return; }
        case CmdArgType::DEV_LONG: { Tango::DevLong v = static_cast<Tango::DevLong>(std::stol(value,nullptr,0)); dd << v; return; }
        case CmdArgType::DEV_ULONG: { Tango::DevULong v = static_cast<Tango::DevULong>(std::stoul(value,nullptr,0)); dd << v; return; }
        case CmdArgType::DEV_LONG64: { Tango::DevLong64 v = static_cast<Tango::DevLong64>(std::stoll(value,nullptr,0)); dd << v; return; }
        case CmdArgType::DEV_ULONG64: { Tango::DevULong64 v = static_cast<Tango::DevULong64>(std::stoull(value,nullptr,0)); dd << v; return; }
        case CmdArgType::DEV_FLOAT: { float v = std::stof(value); dd << v; return; }
        case CmdArgType::DEV_DOUBLE: { double v = std::stod(value); dd << v; return; }
        case CmdArgType::DEV_STRING: { std::string s = value; dd << s; return; }
        case CmdArgType::DEV_STATE: { Tango::DevState v = parse_state(value); dd << v; return; }

        case CmdArgType::DEVVAR_CHARARRAY: {
            auto toks = csv_split(value);
            std::vector<unsigned char> v;
            for (auto& t : toks) v.push_back(static_cast<unsigned char>(std::stoul(t,nullptr,0)));
            dd << v; return;
        }
        case CmdArgType::DEVVAR_SHORTARRAY: {
            auto toks = csv_split(value);
            std::vector<short> v;
            for (auto& t : toks) v.push_back(static_cast<short>(std::stoi(t,nullptr,0)));
            dd << v; return;
        }
        case CmdArgType::DEVVAR_LONGARRAY: {
            auto toks = csv_split(value);
            std::vector<Tango::DevLong> v;
            for (auto& t : toks) v.push_back(static_cast<Tango::DevLong>(std::stol(t,nullptr,0)));
            dd << v; return;
        }
        case CmdArgType::DEVVAR_FLOATARRAY: {
            auto toks = csv_split(value);
            std::vector<float> v;
            for (auto& t : toks) v.push_back(std::stof(t));
            dd << v; return;
        }
        case CmdArgType::DEVVAR_DOUBLEARRAY: {
            auto toks = csv_split(value);
            std::vector<double> v;
            for (auto& t : toks) v.push_back(std::stod(t));
            dd << v; return;
        }
        case CmdArgType::DEVVAR_USHORTARRAY: {
            auto toks = csv_split(value);
            std::vector<unsigned short> v;
            for (auto& t : toks) v.push_back(static_cast<unsigned short>(std::stoul(t,nullptr,0)));
            dd << v; return;
        }
        case CmdArgType::DEVVAR_ULONGARRAY: {
            auto toks = csv_split(value);
            std::vector<Tango::DevULong> v;
            for (auto& t : toks) v.push_back(static_cast<Tango::DevULong>(std::stoul(t,nullptr,0)));
            dd << v; return;
        }
        case CmdArgType::DEVVAR_LONG64ARRAY: {
            auto toks = csv_split(value);
            std::vector<Tango::DevLong64> v;
            for (auto& t : toks) v.push_back(static_cast<Tango::DevLong64>(std::stoll(t,nullptr,0)));
            dd << v; return;
        }
        case CmdArgType::DEVVAR_ULONG64ARRAY: {
            auto toks = csv_split(value);
            std::vector<Tango::DevULong64> v;
            for (auto& t : toks) v.push_back(static_cast<Tango::DevULong64>(std::stoull(t,nullptr,0)));
            dd << v; return;
        }
        case CmdArgType::DEVVAR_STRINGARRAY: {
            auto v = csv_split(value);
            dd << v; return;
        }
        case CmdArgType::DEVVAR_LONGSTRINGARRAY: {
            size_t fi = value.find('['), fc = value.find(']');
            size_t si = fc != std::string::npos ? value.find('[', fc) : std::string::npos;
            size_t sc = si != std::string::npos ? value.find(']', si+1) : std::string::npos;
            if (fi==std::string::npos||fc==std::string::npos||si==std::string::npos||sc==std::string::npos)
                throw std::invalid_argument("expected [longs][strings]");
            auto ntoks = csv_split(value.substr(fi+1, fc-fi-1));
            auto stoks = csv_split(value.substr(si+1, sc-si-1));
            Tango::DevVarLongStringArray lsa;
            lsa.lvalue.length(ntoks.size());
            for (size_t i = 0; i < ntoks.size(); ++i)
                lsa.lvalue[i] = static_cast<Tango::DevLong>(std::stol(ntoks[i],nullptr,0));
            lsa.svalue.length(stoks.size());
            for (size_t i = 0; i < stoks.size(); ++i)
                lsa.svalue[i] = Tango::string_dup(stoks[i].c_str());
            dd << lsa; return;
        }
        case CmdArgType::DEVVAR_DOUBLESTRINGARRAY: {
            size_t fi = value.find('['), fc = value.find(']');
            size_t si = fc != std::string::npos ? value.find('[', fc) : std::string::npos;
            size_t sc = si != std::string::npos ? value.find(']', si+1) : std::string::npos;
            if (fi==std::string::npos||fc==std::string::npos||si==std::string::npos||sc==std::string::npos)
                throw std::invalid_argument("expected [doubles][strings]");
            auto ntoks = csv_split(value.substr(fi+1, fc-fi-1));
            auto stoks = csv_split(value.substr(si+1, sc-si-1));
            Tango::DevVarDoubleStringArray dsa;
            dsa.dvalue.length(ntoks.size());
            for (size_t i = 0; i < ntoks.size(); ++i)
                dsa.dvalue[i] = std::stod(ntoks[i]);
            dsa.svalue.length(stoks.size());
            for (size_t i = 0; i < stoks.size(); ++i)
                dsa.svalue[i] = Tango::string_dup(stoks[i].c_str());
            dd << dsa; return;
        }
        case CmdArgType::DEV_VOID: default: return;
    }
}

static std::string extract_dd(Tango::DeviceData& dd, CmdArgType type) {
    if (dd.is_empty()) return "(void)";
    try {
        switch (type) {
            case CmdArgType::DEV_BOOLEAN: { bool v; dd >> v; return v ? "true" : "false"; }
            case CmdArgType::DEV_UCHAR:
            case CmdArgType::DEV_USHORT: { unsigned short v; dd >> v; return std::to_string(v); }
            case CmdArgType::DEV_SHORT: { short v; dd >> v; return std::to_string(v); }
            case CmdArgType::DEV_LONG: { Tango::DevLong v; dd >> v; return std::to_string(v); }
            case CmdArgType::DEV_ULONG: { Tango::DevULong v; dd >> v; return std::to_string(v); }
            case CmdArgType::DEV_LONG64: { Tango::DevLong64 v; dd >> v; return std::to_string(v); }
            case CmdArgType::DEV_ULONG64: { Tango::DevULong64 v; dd >> v; return std::to_string(v); }
            case CmdArgType::DEV_FLOAT: { float v; dd >> v; return std::to_string(v); }
            case CmdArgType::DEV_DOUBLE: { double v; dd >> v; return std::to_string(v); }
            case CmdArgType::DEV_STRING: { std::string v; dd >> v; return v; }
            case CmdArgType::DEV_STATE: { Tango::DevState v; dd >> v; return state_str(v); }
            case CmdArgType::DEVVAR_CHARARRAY: { std::vector<unsigned char> v; dd >> v; std::vector<unsigned> uv(v.begin(),v.end()); return join_values(uv); }
            case CmdArgType::DEVVAR_SHORTARRAY: { std::vector<short> v; dd >> v; return join_values(v); }
            case CmdArgType::DEVVAR_LONGARRAY: { std::vector<Tango::DevLong> v; dd >> v; return join_values(v); }
            case CmdArgType::DEVVAR_FLOATARRAY: { std::vector<float> v; dd >> v; return join_values(v); }
            case CmdArgType::DEVVAR_DOUBLEARRAY: { std::vector<double> v; dd >> v; return join_values(v); }
            case CmdArgType::DEVVAR_USHORTARRAY: { std::vector<unsigned short> v; dd >> v; return join_values(v); }
            case CmdArgType::DEVVAR_ULONGARRAY: { std::vector<Tango::DevULong> v; dd >> v; return join_values(v); }
            case CmdArgType::DEVVAR_LONG64ARRAY: { std::vector<Tango::DevLong64> v; dd >> v; return join_values(v); }
            case CmdArgType::DEVVAR_ULONG64ARRAY: { std::vector<Tango::DevULong64> v; dd >> v; return join_values(v); }
            case CmdArgType::DEVVAR_STRINGARRAY: { std::vector<std::string> v; dd >> v; return join_strings(v); }
            case CmdArgType::DEVVAR_LONGSTRINGARRAY: {
                const Tango::DevVarLongStringArray* v = nullptr;
                dd >> v;
                if (!v) return "";
                std::ostringstream oss;
                oss << '[';
                for (size_t i = 0; i < v->lvalue.length(); ++i) { if(i) oss<<','; oss<<v->lvalue[i]; }
                oss << "][";
                for (size_t i = 0; i < v->svalue.length(); ++i) { if(i) oss<<','; oss<<v->svalue[i].in(); }
                oss << ']';
                return oss.str();
            }
            case CmdArgType::DEVVAR_DOUBLESTRINGARRAY: {
                const Tango::DevVarDoubleStringArray* v = nullptr;
                dd >> v;
                if (!v) return "";
                std::ostringstream oss;
                oss << '[';
                for (size_t i = 0; i < v->dvalue.length(); ++i) { if(i) oss<<','; oss<<v->dvalue[i]; }
                oss << "][";
                for (size_t i = 0; i < v->svalue.length(); ++i) { if(i) oss<<','; oss<<v->svalue[i].in(); }
                oss << ']';
                return oss.str();
            }
            default: return "(unsupported)";
        }
    } catch (...) { return "extract error"; }
}

// ── Public methods ─────────────────────────────────────────────────────────────

DbResult<std::vector<AttributeInfo>> DeviceSession::get_attribute_info() {
    try {
        std::unique_ptr<Tango::AttributeInfoListEx> tinfos(proxy_->attribute_list_query_ex());
        std::vector<AttributeInfo> result;
        result.reserve(tinfos->size());
        for (const auto& ti : *tinfos) {
            AttributeInfo ai;
            ai.name        = ti.name;
            ai.data_type   = static_cast<AttrDataType>(ti.data_type);
            ai.data_format = static_cast<AttrDataFormat>(ti.data_format);
            ai.writable    = static_cast<AttrWriteType>(ti.writable);
            ai.label       = ti.label;
            ai.unit        = ti.unit;
            ai.description = ti.description;
            ai.max_dim_x   = ti.max_dim_x;
            ai.max_dim_y   = ti.max_dim_y;
            for (size_t i = 0; i < ti.enum_labels.size(); ++i)
                ai.enum_labels.push_back(std::string(ti.enum_labels[i]));
            result.push_back(std::move(ai));
        }
        return result;
    } catch (const Tango::DevFailed& e) { return DbError{tango_error_str(e)}; }
}

DbResult<std::vector<CommandInfo>> DeviceSession::get_command_info() {
    try {
        Tango::CommandInfoList* tlist = proxy_->command_list_query();
        std::vector<CommandInfo> result;
        result.reserve(tlist->size());
        for (const auto& tc : *tlist) {
            CommandInfo ci;
            ci.name          = tc.cmd_name;
            ci.in_type       = static_cast<CmdArgType>(tc.in_type);
            ci.out_type      = static_cast<CmdArgType>(tc.out_type);
            ci.in_type_desc  = tc.in_type_desc;
            ci.out_type_desc = tc.out_type_desc;
            result.push_back(std::move(ci));
        }
        delete tlist;
        return result;
    } catch (const Tango::DevFailed& e) { return DbError{tango_error_str(e)}; }
}

DbResult<std::vector<std::string>> DeviceSession::get_pipe_list() {
    try {
        std::unique_ptr<std::vector<std::string>> p(proxy_->get_pipe_list());
        return p ? std::vector<std::string>(*p) : std::vector<std::string>{};
    } catch (...) {
        return std::vector<std::string>{};  // pipes optional; unsupported → empty
    }
}

DbResult<AttributeValue> DeviceSession::read_attribute(const std::string& attr_name,
                                                         const AttributeInfo& info) {
    try {
        Tango::DeviceAttribute da = proxy_->read_attribute(attr_name);
        AttributeValue av;
        av.attr_name = attr_name;
        av.quality   = quality_name(da.get_quality());
        av.timestamp = format_timestamp(da.get_date());
        av.dim_x     = da.get_dim_x();
        av.dim_y     = da.get_dim_y();
        av.value     = extract_da_value(da, info);
        return av;
    } catch (const Tango::DevFailed& e) { return DbError{tango_error_str(e)}; }
}

DbVoidResult DeviceSession::write_attribute(const std::string& attr_name,
                                              const std::string& value,
                                              const AttributeInfo& info) {
    try {
        Tango::DeviceAttribute da;
        insert_da(da, attr_name, value, info);
        proxy_->write_attribute(da);
        return std::nullopt;
    } catch (const Tango::DevFailed& e) { return DbError{tango_error_str(e)}; }
      catch (const std::exception& e)   { return DbError{e.what()}; }
}

DbResult<std::string> DeviceSession::execute_command(const std::string& command,
                                                       const std::string& argin,
                                                       CmdArgType in_type, CmdArgType out_type) {
    try {
        Tango::DeviceData dd_in;
        if (cmd_arg_has_input(in_type))
            insert_dd(dd_in, argin, in_type);
        Tango::DeviceData dd_out = proxy_->command_inout(command, dd_in);
        return extract_dd(dd_out, out_type);
    } catch (const Tango::DevFailed& e) { return DbError{tango_error_str(e)}; }
      catch (const std::exception& e)   { return DbError{e.what()}; }
}

DbResult<std::string> DeviceSession::read_pipe(const std::string& pipe_name) {
    try {
        Tango::DevicePipe dp = proxy_->read_pipe(pipe_name);
        std::ostringstream oss;
        oss << dp.get_name() << '\n';
        size_t nb = dp.get_data_elt_nb();
        for (size_t i = 0; i < nb; ++i)
            oss << "  [" << i << "] " << dp.get_data_elt_name(i) << '\n';
        return oss.str();
    } catch (const Tango::DevFailed& e) { return DbError{tango_error_str(e)}; }
}

DbResult<std::pair<std::string,std::string>> DeviceSession::read_state_and_status() {
    try {
        Tango::DevState s  = proxy_->state();
        std::string status = proxy_->status();
        return std::make_pair(state_str(s), status);
    } catch (const Tango::DevFailed& e) { return DbError{tango_error_str(e)}; }
}

DbResult<std::vector<std::string>> DeviceSession::read_black_box(int nb) {
    try {
        std::unique_ptr<std::vector<std::string>> raw(proxy_->black_box(nb));
        if (!raw) return std::vector<std::string>{};
        return std::vector<std::string>(std::move(*raw));
    } catch (const Tango::DevFailed& e) { return DbError{tango_error_str(e)}; }
}

DbResult<DeviceInfo> DeviceSession::get_device_info() {
    try {
        const Tango::DeviceInfo& ti = proxy_->info();
        DeviceInfo di;
        di.dev_class      = ti.dev_class;
        di.server_id      = ti.server_id;
        di.server_host    = ti.server_host;
        di.server_version = ti.server_version;
        di.doc_url        = ti.doc_url;
        di.dev_type       = ti.dev_type;
        return di;
    } catch (const Tango::DevFailed& e) { return DbError{tango_error_str(e)}; }
}

int DeviceSession::ping_us() {
    try { return static_cast<int>(proxy_->ping()); }
    catch (...) { return -1; }
}

}  // namespace tango
