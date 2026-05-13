#include "TangoArgType.hpp"

namespace tango {

std::string_view cmd_arg_type_name(CmdArgType t) {
    switch (t) {
        case CmdArgType::DEV_VOID:               return "DEV_VOID";
        case CmdArgType::DEV_BOOLEAN:            return "DEV_BOOLEAN";
        case CmdArgType::DEV_SHORT:              return "DEV_SHORT";
        case CmdArgType::DEV_LONG:               return "DEV_LONG";
        case CmdArgType::DEV_FLOAT:              return "DEV_FLOAT";
        case CmdArgType::DEV_DOUBLE:             return "DEV_DOUBLE";
        case CmdArgType::DEV_USHORT:             return "DEV_USHORT";
        case CmdArgType::DEV_ULONG:              return "DEV_ULONG";
        case CmdArgType::DEV_STRING:             return "DEV_STRING";
        case CmdArgType::DEV_STATE:              return "DEV_STATE";
        case CmdArgType::DEV_UCHAR:              return "DEV_UCHAR";
        case CmdArgType::DEV_LONG64:             return "DEV_LONG64";
        case CmdArgType::DEV_ULONG64:            return "DEV_ULONG64";
        case CmdArgType::DEVVAR_CHARARRAY:       return "DEVVAR_CHARARRAY";
        case CmdArgType::DEVVAR_SHORTARRAY:      return "DEVVAR_SHORTARRAY";
        case CmdArgType::DEVVAR_LONGARRAY:       return "DEVVAR_LONGARRAY";
        case CmdArgType::DEVVAR_FLOATARRAY:      return "DEVVAR_FLOATARRAY";
        case CmdArgType::DEVVAR_DOUBLEARRAY:     return "DEVVAR_DOUBLEARRAY";
        case CmdArgType::DEVVAR_USHORTARRAY:     return "DEVVAR_USHORTARRAY";
        case CmdArgType::DEVVAR_ULONGARRAY:      return "DEVVAR_ULONGARRAY";
        case CmdArgType::DEVVAR_STRINGARRAY:     return "DEVVAR_STRINGARRAY";
        case CmdArgType::DEVVAR_LONGSTRINGARRAY: return "DEVVAR_LONGSTRINGARRAY";
        case CmdArgType::DEVVAR_DOUBLESTRINGARRAY: return "DEVVAR_DOUBLESTRINGARRAY";
        case CmdArgType::DEVVAR_LONG64ARRAY:     return "DEVVAR_LONG64ARRAY";
        case CmdArgType::DEVVAR_ULONG64ARRAY:    return "DEVVAR_ULONG64ARRAY";
        default:                                 return "UNKNOWN";
    }
}

bool cmd_arg_has_input(CmdArgType t) {
    return t != CmdArgType::DEV_VOID;
}

bool attr_is_writable(AttrWriteType wt) {
    return wt == AttrWriteType::READ_WITH_WRITE
        || wt == AttrWriteType::READ_WRITE
        || wt == AttrWriteType::WRITE;
}

}  // namespace tango
