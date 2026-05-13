#pragma once
#include <string_view>

namespace tango {

enum class AttrDataType : int {
    DEV_BOOLEAN = 1, DEV_UCHAR = 23, DEV_SHORT = 2,  DEV_USHORT = 6,
    DEV_LONG    = 3, DEV_ULONG  = 7, DEV_LONG64 = 27, DEV_ULONG64 = 28,
    DEV_FLOAT   = 4, DEV_DOUBLE = 5, DEV_STRING = 8,
    DEV_STATE   = 19, DEV_ENCODED = 29, DEV_ENUM = 30,
};

enum class AttrDataFormat : int { SCALAR = 0, SPECTRUM = 1, IMAGE = 2 };

enum class AttrWriteType : int {
    READ = 0, READ_WITH_WRITE = 1, READ_WRITE = 2, WRITE = 3
};

enum class CmdArgType : int {
    DEV_VOID    = 0,  DEV_BOOLEAN = 1,  DEV_SHORT  = 2,  DEV_LONG   = 3,
    DEV_FLOAT   = 4,  DEV_DOUBLE  = 5,  DEV_USHORT = 6,  DEV_ULONG  = 7,
    DEV_STRING  = 8,  DEV_STATE   = 19, DEV_UCHAR  = 23,
    DEV_LONG64  = 27, DEV_ULONG64 = 28,
    DEVVAR_CHARARRAY       = 9,  DEVVAR_SHORTARRAY      = 10, DEVVAR_LONGARRAY       = 11,
    DEVVAR_FLOATARRAY      = 12, DEVVAR_DOUBLEARRAY     = 13, DEVVAR_USHORTARRAY     = 14,
    DEVVAR_ULONGARRAY      = 15, DEVVAR_STRINGARRAY     = 16, DEVVAR_LONGSTRINGARRAY = 17,
    DEVVAR_DOUBLESTRINGARRAY = 18, DEVVAR_LONG64ARRAY   = 31, DEVVAR_ULONG64ARRAY   = 32,
};

std::string_view cmd_arg_type_name(CmdArgType t);
bool cmd_arg_has_input(CmdArgType t);
bool attr_is_writable(AttrWriteType wt);

}  // namespace tango
