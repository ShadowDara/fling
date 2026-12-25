#include "std/stdcpp.hpp"
#include "frontend/errors.hpp"
#include "runtime/envirments.hpp"
#include "runtime/cxxstd/dllloader.hpp"
#include "runtime/eval/expressions.hpp"

#include <ffi.h>

#include <cmath>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

using fling::runtime::RuntimeVal;
using fling::runtime::envirment::Environment;

namespace {

enum class FfiKind {
    Void,
    Signed8,
    Unsigned8,
    Signed16,
    Unsigned16,
    Signed32,
    Unsigned32,
    Signed64,
    Unsigned64,
    Long,
    ULong,
    Float,
    Double,
    Bool,
    String,
    Pointer
};

struct FfiTypeSpec {
    ffi_type* type = nullptr;
    FfiKind kind = FfiKind::Void;
};

struct CallbackRecord {
    ffi_cif cif{};
    ffi_closure* closure = nullptr;
    void* code = nullptr;
    std::vector<ffi_type*> ffiArgTypes;
    std::vector<FfiTypeSpec> argTypes;
    FfiTypeSpec returnType;
    std::string functionName;
    std::shared_ptr<Environment> environment;
    std::string returnString;
};

struct FfiStorage {
    std::vector<std::max_align_t> bytes;

    explicit FfiStorage(std::size_t size)
        : bytes((size + sizeof(std::max_align_t) - 1) /
                sizeof(std::max_align_t))
    {
    }

    void* data()
    {
        return bytes.data();
    }
};

std::unordered_map<int, void*> dllHandles;
std::unordered_map<int, void*> pointerHandles;
std::unordered_map<int, std::unique_ptr<CallbackRecord>> callbackHandles;
int nextDllHandle = 1;
int nextPointerHandle = 1;
int nextCallbackHandle = 1;
thread_local std::string callbackError;

bool parseType(const std::string& name, FfiTypeSpec& result)
{
    std::string type = name;
    for (char& character : type)
    {
        character = static_cast<char>(
            std::tolower(static_cast<unsigned char>(character)));
    }

    if (type == "v" || type == "void")
    {
        result = { &ffi_type_void, FfiKind::Void };
    }
    else if (type == "i8" || type == "sint8" || type == "char")
    {
        result = { &ffi_type_sint8, FfiKind::Signed8 };
    }
    else if (type == "u8" || type == "uint8" || type == "uchar")
    {
        result = { &ffi_type_uint8, FfiKind::Unsigned8 };
    }
    else if (type == "i16" || type == "sint16" || type == "short")
    {
        result = { &ffi_type_sint16, FfiKind::Signed16 };
    }
    else if (type == "u16" || type == "uint16" || type == "ushort")
    {
        result = { &ffi_type_uint16, FfiKind::Unsigned16 };
    }
    else if (type == "i32" || type == "sint32" || type == "int")
    {
        result = { &ffi_type_sint32, FfiKind::Signed32 };
    }
    else if (type == "u32" || type == "uint32" || type == "uint")
    {
        result = { &ffi_type_uint32, FfiKind::Unsigned32 };
    }
    else if (type == "i64" || type == "sint64" || type == "longlong")
    {
        result = { &ffi_type_sint64, FfiKind::Signed64 };
    }
    else if (type == "u64" || type == "uint64" || type == "ulonglong")
    {
        result = { &ffi_type_uint64, FfiKind::Unsigned64 };
    }
    else if (type == "l" || type == "long")
    {
        result = { &ffi_type_slong, FfiKind::Long };
    }
    else if (type == "ul" || type == "ulong")
    {
        result = { &ffi_type_ulong, FfiKind::ULong };
    }
    else if (type == "size_t" || type == "usize")
    {
        result = { &ffi_type_ulong, FfiKind::ULong };
    }
    else if (type == "ssize_t" || type == "isize")
    {
        result = { &ffi_type_slong, FfiKind::Long };
    }
    else if (type == "f" || type == "float" || type == "f32")
    {
        result = { &ffi_type_float, FfiKind::Float };
    }
    else if (type == "d" || type == "double" || type == "f64")
    {
        result = { &ffi_type_double, FfiKind::Double };
    }
    else if (type == "b" || type == "bool")
    {
        result = { &ffi_type_uint8, FfiKind::Bool };
    }
    else if (type == "s" || type == "str" || type == "string" ||
             type == "char*")
    {
        result = { &ffi_type_pointer, FfiKind::String };
    }
    else if (type == "p" || type == "ptr" || type == "pointer")
    {
        result = { &ffi_type_pointer, FfiKind::Pointer };
    }
    else
    {
        return false;
    }

    return true;
}

bool validHandle(const RuntimeVal& value)
{
    double number = 0.0;
    if (value.type == RuntimeVal::Type::Number ||
        value.type == RuntimeVal::Type::Float)
    {
        number = value.number;
    }
    else if (value.type == RuntimeVal::Type::Integer)
    {
        number = value.integer;
    }
    else
    {
        return false;
    }

    return std::isfinite(number) &&
           number >= 1.0 &&
           number <= std::numeric_limits<int>::max() &&
           number == std::trunc(number);
}

bool validCallbackHandle(const RuntimeVal& value)
{
    double number = 0.0;
    if (value.type == RuntimeVal::Type::Number ||
        value.type == RuntimeVal::Type::Float)
    {
        number = value.number;
    }
    else if (value.type == RuntimeVal::Type::Integer)
    {
        number = value.integer;
    }
    else
    {
        return false;
    }

    return std::isfinite(number) &&
           number <= -1.0 &&
           number >= std::numeric_limits<int>::min() &&
           number == std::trunc(number);
}

int handleNumber(const RuntimeVal& value)
{
    if (value.type == RuntimeVal::Type::Integer)
    {
        return value.integer;
    }
    if (value.type == RuntimeVal::Type::Number ||
        value.type == RuntimeVal::Type::Float)
    {
        return static_cast<int>(value.number);
    }
    return 0;
}

void* getDllHandle(const RuntimeVal& value)
{
    if (!validHandle(value))
    {
        return nullptr;
    }

    auto found = dllHandles.find(handleNumber(value));
    return found == dllHandles.end() ? nullptr : found->second;
}

RuntimeVal storePointer(void* pointer)
{
    if (!pointer)
    {
        return RuntimeVal::Number(0);
    }

    const int handle = nextPointerHandle++;
    pointerHandles.emplace(handle, pointer);
    return RuntimeVal::Number(static_cast<float>(handle));
}

void* resolvePointer(const RuntimeVal& value)
{
    if (value.type != RuntimeVal::Type::Number &&
        value.type != RuntimeVal::Type::Integer &&
        value.type != RuntimeVal::Type::Float)
    {
        throw fling::RuntimeError("Pointer argument must be a handle");
    }

    const double number = value.type == RuntimeVal::Type::Integer
        ? value.integer
        : value.number;
    if (!std::isfinite(number) ||
        number != std::trunc(number) ||
        number > std::numeric_limits<int>::max() ||
        number < std::numeric_limits<int>::min())
    {
        throw fling::RuntimeError("Pointer argument must be an integer handle");
    }

    const int handle = static_cast<int>(number);
    if (handle == 0)
    {
        return nullptr;
    }

    if (handle < 0)
    {
        auto found = callbackHandles.find(-handle);
        if (found == callbackHandles.end())
        {
            throw fling::RuntimeError("Invalid callback handle");
        }
        return found->second->code;
    }

    auto found = pointerHandles.find(handle);
    if (found == pointerHandles.end())
    {
        throw fling::RuntimeError("Invalid pointer handle");
    }
    return found->second;
}

double numericValue(const RuntimeVal& value)
{
    switch (value.type)
    {
    case RuntimeVal::Type::Number:
    case RuntimeVal::Type::Float:
        return value.number;
    case RuntimeVal::Type::Integer:
        return value.integer;
    case RuntimeVal::Type::Boolean:
        return value.bvalue ? 1.0 : 0.0;
    default:
        throw fling::RuntimeError("Expected a numeric Fling value");
    }
}

template<typename T>
T checkedInteger(const RuntimeVal& value)
{
    const double number = numericValue(value);
    if (!std::isfinite(number) || number != std::trunc(number))
    {
        throw fling::RuntimeError("Expected an integer Fling value");
    }

    const long double converted = number;
    if (converted < static_cast<long double>(std::numeric_limits<T>::min()) ||
        converted > static_cast<long double>(std::numeric_limits<T>::max()))
    {
        throw fling::RuntimeError("Integer Fling value is out of range");
    }
    return static_cast<T>(number);
}

void writeValue(
    const FfiTypeSpec& spec,
    const RuntimeVal& value,
    void* storage)
{
    if (value.type == RuntimeVal::Type::Null)
    {
        std::memset(storage, 0, spec.type->size);
        return;
    }

    switch (spec.kind)
    {
    case FfiKind::Signed8:
        *static_cast<int8_t*>(storage) = checkedInteger<int8_t>(value);
        break;
    case FfiKind::Unsigned8:
        *static_cast<uint8_t*>(storage) = checkedInteger<uint8_t>(value);
        break;
    case FfiKind::Signed16:
        *static_cast<int16_t*>(storage) = checkedInteger<int16_t>(value);
        break;
    case FfiKind::Unsigned16:
        *static_cast<uint16_t*>(storage) = checkedInteger<uint16_t>(value);
        break;
    case FfiKind::Signed32:
        *static_cast<int32_t*>(storage) = checkedInteger<int32_t>(value);
        break;
    case FfiKind::Unsigned32:
        *static_cast<uint32_t*>(storage) = checkedInteger<uint32_t>(value);
        break;
    case FfiKind::Signed64:
        *static_cast<int64_t*>(storage) = checkedInteger<int64_t>(value);
        break;
    case FfiKind::Unsigned64:
        *static_cast<uint64_t*>(storage) = checkedInteger<uint64_t>(value);
        break;
    case FfiKind::Long:
        *static_cast<long*>(storage) = checkedInteger<long>(value);
        break;
    case FfiKind::ULong:
        *static_cast<unsigned long*>(storage) =
            checkedInteger<unsigned long>(value);
        break;
    case FfiKind::Float:
        *static_cast<float*>(storage) =
            static_cast<float>(numericValue(value));
        break;
    case FfiKind::Double:
        *static_cast<double*>(storage) = numericValue(value);
        break;
    case FfiKind::Bool:
        if (value.type != RuntimeVal::Type::Boolean)
        {
            throw fling::RuntimeError("Expected a boolean Fling value");
        }
        *static_cast<uint8_t*>(storage) = value.bvalue ? 1 : 0;
        break;
    case FfiKind::String:
        if (value.type != RuntimeVal::Type::String)
        {
            throw fling::RuntimeError("Expected a string Fling value");
        }
        *static_cast<const char**>(storage) = value.str.c_str();
        break;
    case FfiKind::Pointer:
        *static_cast<void**>(storage) = resolvePointer(value);
        break;
    case FfiKind::Void:
        throw fling::RuntimeError("Void is only valid as a return type");
    }
}

RuntimeVal readValue(const FfiTypeSpec& spec, const void* storage)
{
    switch (spec.kind)
    {
    case FfiKind::Void:
        return RuntimeVal::Null();
    case FfiKind::Signed8:
        return RuntimeVal::Integer(
            *static_cast<const int8_t*>(storage));
    case FfiKind::Unsigned8:
        return RuntimeVal::Integer(
            *static_cast<const uint8_t*>(storage));
    case FfiKind::Signed16:
        return RuntimeVal::Integer(
            *static_cast<const int16_t*>(storage));
    case FfiKind::Unsigned16:
        return RuntimeVal::Integer(
            *static_cast<const uint16_t*>(storage));
    case FfiKind::Signed32:
        return RuntimeVal::Integer(
            *static_cast<const int32_t*>(storage));
    case FfiKind::Unsigned32:
        return RuntimeVal::Number(
            static_cast<float>(*static_cast<const uint32_t*>(storage)));
    case FfiKind::Signed64:
        return RuntimeVal::Number(
            static_cast<float>(*static_cast<const int64_t*>(storage)));
    case FfiKind::Unsigned64:
        return RuntimeVal::Number(
            static_cast<float>(*static_cast<const uint64_t*>(storage)));
    case FfiKind::Long:
        return RuntimeVal::Number(
            static_cast<float>(*static_cast<const long*>(storage)));
    case FfiKind::ULong:
        return RuntimeVal::Number(
            static_cast<float>(*static_cast<const unsigned long*>(storage)));
    case FfiKind::Float:
        return RuntimeVal::Float(
            *static_cast<const float*>(storage));
    case FfiKind::Double:
        return RuntimeVal::Float(
            static_cast<float>(*static_cast<const double*>(storage)));
    case FfiKind::Bool:
        return RuntimeVal::Boolean(
            *static_cast<const uint8_t*>(storage) != 0);
    case FfiKind::String:
    {
        const char* text = *static_cast<char* const*>(storage);
        return text ? RuntimeVal::String(text) : RuntimeVal::Null();
    }
    case FfiKind::Pointer:
    {
        void* pointer = *static_cast<void* const*>(storage);
        return storePointer(pointer);
    }
    }

    return RuntimeVal::Null();
}

std::unique_ptr<fling::ast::Expr> runtimeValueToAst(
    const RuntimeVal& value)
{
    switch (value.type)
    {
    case RuntimeVal::Type::Null:
        return std::make_unique<fling::ast::Identifier>("null");
    case RuntimeVal::Type::Number:
    case RuntimeVal::Type::Float:
        return std::make_unique<fling::ast::NumericLiteral>(value.number);
    case RuntimeVal::Type::Integer:
        return std::make_unique<fling::ast::NumericLiteral>(value.integer);
    case RuntimeVal::Type::String:
        return std::make_unique<fling::ast::StringLiteral>(value.str);
    case RuntimeVal::Type::Boolean:
        return std::make_unique<fling::ast::Identifier>(
            value.bvalue ? "true" : "false");
    default:
        throw fling::RuntimeError(
            "Callback result cannot be converted to a Fling value");
    }
}

RuntimeVal callFlingFunction(
    CallbackRecord& record,
    const std::vector<RuntimeVal>& arguments)
{
    std::vector<std::unique_ptr<fling::ast::Expr>> astArguments;
    astArguments.reserve(arguments.size());
    for (const RuntimeVal& argument : arguments)
    {
        astArguments.push_back(runtimeValueToAst(argument));
    }

    fling::ast::CallExpr call(
        std::make_unique<fling::ast::Identifier>(record.functionName),
        std::move(astArguments));
    return fling::runtime::evaluate(call, record.environment);
}

void callbackDispatch(
    ffi_cif*,
    void* result,
    void** arguments,
    void* userData)
{
    callbackError.clear();
    auto* record = static_cast<CallbackRecord*>(userData);

    try
    {
        std::vector<RuntimeVal> flingArguments;
        flingArguments.reserve(record->argTypes.size());
        for (std::size_t index = 0; index < record->argTypes.size(); ++index)
        {
            flingArguments.push_back(
                readValue(record->argTypes[index], arguments[index]));
        }

        RuntimeVal value = callFlingFunction(*record, flingArguments);
        if (record->returnType.kind == FfiKind::Void)
        {
            return;
        }

        if (record->returnType.kind == FfiKind::String &&
            value.type == RuntimeVal::Type::String)
        {
            record->returnString = value.str;
            const char* text = record->returnString.c_str();
            std::memcpy(result, &text, sizeof(text));
            return;
        }

        writeValue(record->returnType, value, result);
    }
    catch (const std::exception& error)
    {
        callbackError = error.what();
        if (result && record->returnType.type)
        {
            std::memset(result, 0, record->returnType.type->size);
        }
    }
    catch (...)
    {
        callbackError = "Unknown callback error";
        if (result && record->returnType.type)
        {
            std::memset(result, 0, record->returnType.type->size);
        }
    }
}

std::vector<FfiTypeSpec> parseArgumentTypes(
    const RuntimeVal& typeArray)
{
    if (typeArray.type != RuntimeVal::Type::Array)
    {
        throw fling::RuntimeError("DLL argument types must be an array");
    }

    std::vector<FfiTypeSpec> types;
    types.reserve(typeArray.elements.size());
    for (const RuntimeVal& element : typeArray.elements)
    {
        if (element.type != RuntimeVal::Type::String)
        {
            throw fling::RuntimeError("DLL argument type must be a string");
        }

        FfiTypeSpec type;
        if (!parseType(element.str, type))
        {
            throw fling::RuntimeError(
                "Unknown DLL argument type: " + element.str);
        }
        if (type.kind == FfiKind::Void)
        {
            throw fling::RuntimeError(
                "Void is only valid as a DLL return type");
        }
        types.push_back(type);
    }
    return types;
}

RuntimeVal callFlexible(
    const std::vector<RuntimeVal>& args)
{
    void* library = getDllHandle(args[0]);
    if (!library)
    {
        return RuntimeVal::Boolean(false);
    }

    if (args[2].type != RuntimeVal::Type::String)
    {
        throw fling::RuntimeError("DLL return type must be a string");
    }

    FfiTypeSpec returnType;
    if (!parseType(args[2].str, returnType))
    {
        throw fling::RuntimeError(
            "Unknown DLL return type: " + args[2].str);
    }

    std::vector<FfiTypeSpec> argTypes = parseArgumentTypes(args[3]);
    if (args[4].type != RuntimeVal::Type::Array)
    {
        throw fling::RuntimeError("DLL arguments must be an array");
    }
    if (argTypes.size() != args[4].elements.size())
    {
        throw fling::RuntimeError(
            "DLL argument type and value counts must match");
    }

    std::vector<ffi_type*> ffiArgTypes;
    ffiArgTypes.reserve(argTypes.size());
    for (const FfiTypeSpec& type : argTypes)
    {
        ffiArgTypes.push_back(type.type);
    }

    ffi_cif cif{};
    const ffi_status status = ffi_prep_cif(
        &cif,
        FFI_DEFAULT_ABI,
        static_cast<unsigned int>(argTypes.size()),
        returnType.type,
        ffiArgTypes.data());
    if (status != FFI_OK)
    {
        throw fling::RuntimeError("Could not prepare DLL function signature");
    }

    std::vector<FfiStorage> storages;
    std::vector<void*> values;
    storages.reserve(argTypes.size());
    values.reserve(argTypes.size());
    for (std::size_t index = 0; index < argTypes.size(); ++index)
    {
        storages.emplace_back(argTypes[index].type->size);
        writeValue(
            argTypes[index],
            args[4].elements[index],
            storages.back().data());
        values.push_back(storages.back().data());
    }

    FfiStorage result(returnType.type->size);
    callbackError.clear();
    void* symbol = native_symbol(library, args[1].str.c_str());
    if (!symbol)
    {
        return RuntimeVal::Boolean(false);
    }
    ffi_call(
        &cif,
        reinterpret_cast<void (*)()>(symbol),
        result.data(),
        values.data());

    if (!callbackError.empty())
    {
        throw fling::RuntimeError(callbackError);
    }
    return readValue(returnType, result.data());
}

RuntimeVal callLegacy(const std::vector<RuntimeVal>& args)
{
    void* library = getDllHandle(args[0]);
    if (!library)
    {
        return RuntimeVal::Boolean(false);
    }

    void* symbol = native_symbol(library, args[1].str.c_str());
    if (!symbol)
    {
        return RuntimeVal::Boolean(false);
    }

    auto function = reinterpret_cast<void (*)()>(symbol);
    function();
    return RuntimeVal::Boolean(true);
}

RuntimeVal makeCallback(
    const std::vector<RuntimeVal>& args,
    const std::shared_ptr<Environment>& environment)
{
    if (args.size() != 3 ||
        args[0].type != RuntimeVal::Type::String ||
        args[1].type != RuntimeVal::Type::Array ||
        args[2].type != RuntimeVal::Type::String)
    {
        throw fling::RuntimeError(
            "Dll.callback expects return type, argument types and function name");
    }

    FfiTypeSpec returnType;
    if (!parseType(args[0].str, returnType))
    {
        throw fling::RuntimeError(
            "Unknown DLL callback return type: " + args[0].str);
    }

    std::vector<FfiTypeSpec> argTypes = parseArgumentTypes(args[1]);
    if (!environment->hasVar(args[2].str))
    {
        throw fling::RuntimeError(
            "Unknown Fling callback function: " + args[2].str);
    }

    auto record = std::make_unique<CallbackRecord>();
    record->argTypes = argTypes;
    record->returnType = returnType;
    record->functionName = args[2].str;
    record->environment = environment;
    record->ffiArgTypes.reserve(argTypes.size());
    for (const FfiTypeSpec& type : argTypes)
    {
        record->ffiArgTypes.push_back(type.type);
    }

    const ffi_status cifStatus = ffi_prep_cif(
        &record->cif,
        FFI_DEFAULT_ABI,
        static_cast<unsigned int>(argTypes.size()),
        returnType.type,
        record->ffiArgTypes.data());
    if (cifStatus != FFI_OK)
    {
        throw fling::RuntimeError(
            "Could not prepare DLL callback signature");
    }

    record->closure = static_cast<ffi_closure*>(ffi_closure_alloc(
        sizeof(ffi_closure),
        &record->code));
    if (!record->closure)
    {
        throw fling::RuntimeError(
            "Could not allocate DLL callback");
    }

    const ffi_status closureStatus = ffi_prep_closure_loc(
        record->closure,
        &record->cif,
        callbackDispatch,
        record.get(),
        record->code);
    if (closureStatus != FFI_OK)
    {
        ffi_closure_free(record->closure);
        throw fling::RuntimeError(
            "Could not prepare DLL callback");
    }

    const int handle = nextCallbackHandle++;
    callbackHandles.emplace(handle, std::move(record));
    return RuntimeVal::Number(static_cast<float>(-handle));
}

} // namespace

#ifdef FLING_FFI
void load_std_dll(std::shared_ptr<Environment> env)
{
    if (!env)
    {
        return;
    }

    RuntimeVal dll = RuntimeVal::Object();

    dll.properties["open"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<Environment>) -> RuntimeVal
            {
                if (args.empty() ||
                    args[0].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Number(0);
                }

                void* library = native_open(args[0].str.c_str());
                if (!library)
                {
                    return RuntimeVal::Number(0);
                }

                const int handle = nextDllHandle++;
                dllHandles.emplace(handle, library);
                return RuntimeVal::Number(static_cast<float>(handle));
            }));

    dll.properties["close"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<Environment>) -> RuntimeVal
            {
                if (args.empty() || !validHandle(args[0]))
                {
                    return RuntimeVal::Boolean(false);
                }

                const int handle = handleNumber(args[0]);
                auto found = dllHandles.find(handle);
                if (found == dllHandles.end())
                {
                    return RuntimeVal::Boolean(false);
                }

                native_close(found->second);
                dllHandles.erase(found);
                return RuntimeVal::Boolean(true);
            }));

    dll.properties["hasSymbol"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<Environment>) -> RuntimeVal
            {
                if (args.size() < 2 ||
                    args[1].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Boolean(false);
                }

                void* library = getDllHandle(args[0]);
                if (!library)
                {
                    return RuntimeVal::Boolean(false);
                }

                return RuntimeVal::Boolean(
                    native_symbol(library, args[1].str.c_str()) != nullptr);
            }));

    dll.properties["call"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<Environment>) -> RuntimeVal
            {
                if (args.size() == 2 &&
                    args[1].type == RuntimeVal::Type::String)
                {
                    return callLegacy(args);
                }
                if (args.size() == 5 &&
                    args[1].type == RuntimeVal::Type::String)
                {
                    return callFlexible(args);
                }
                throw fling::RuntimeError(
                    "Dll.call expects handle, symbol, or a complete signature");
            }));

    dll.properties["callback"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [env](const std::vector<RuntimeVal>& args,
                  std::shared_ptr<Environment>) -> RuntimeVal
            {
                return makeCallback(args, env);
            }));

    dll.properties["closeCallback"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<Environment>) -> RuntimeVal
            {
                if (args.empty() || !validCallbackHandle(args[0]))
                {
                    return RuntimeVal::Boolean(false);
                }

                const int handle = handleNumber(args[0]);
                if (handle >= 0)
                {
                    return RuntimeVal::Boolean(false);
                }

                auto found = callbackHandles.find(-handle);
                if (found == callbackHandles.end())
                {
                    return RuntimeVal::Boolean(false);
                }

                ffi_closure_free(found->second->closure);
                callbackHandles.erase(found);
                return RuntimeVal::Boolean(true);
            }));

    dll.properties["dropPointer"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<Environment>) -> RuntimeVal
            {
                if (args.empty() || !validHandle(args[0]))
                {
                    return RuntimeVal::Boolean(false);
                }

                const int handle = handleNumber(args[0]);
                if (handle <= 0)
                {
                    return RuntimeVal::Boolean(false);
                }

                return RuntimeVal::Boolean(
                    pointerHandles.erase(handle) != 0);
            }));

    dll.properties["callbackError"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>&,
               std::shared_ptr<Environment>) -> RuntimeVal
            {
                return callbackError.empty()
                    ? RuntimeVal::Null()
                    : RuntimeVal::String(callbackError);
            }));

    env->declareVar("Dll", std::move(dll), true);
}
#endif
