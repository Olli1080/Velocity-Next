#include <XboxInternals/Error.h>
#include <XboxInternals/IO/BaseIO.h>
#include <XboxInternals/ByteOrder.h>
#include <XboxInternals/Narrow.h>
#include <vector>
#include <bit>

namespace XboxInternals
{

BaseIO::BaseIO() :
    byteOrder(EndianType::Big)
{
    // should be implemented by derived class
}

BaseIO::~BaseIO()
{

}

void BaseIO::SetEndian(EndianType endianType)
{
    this->byteOrder = endianType;
}

EndianType BaseIO::GetEndian()
{
    return this->byteOrder;
}

u8 BaseIO::ReadByte()
{
    u8 toReturn;
    ReadBytes(&toReturn, 1);
    return toReturn;
}

i16 BaseIO::ReadInt16()
{
    return static_cast<i16>(ReadWord());
}

u16 BaseIO::ReadWord()
{
    u16 toReturn;
    ReadBytes(reinterpret_cast<u8*>(&toReturn), 2);

    if (byteOrder == EndianType::Big)
        toReturn = ByteOrder::Swap(toReturn);

    return toReturn;
}

u32 BaseIO::ReadInt24(EndianType et)
{
    EndianType orig = byteOrder;

    if(et != EndianType::Default)
        byteOrder = et;

    u32 returnVal = ReadDword();

    if(byteOrder == EndianType::Big)
        returnVal = (returnVal & 0xFFFFFF00) >> 8;
    else
        returnVal = returnVal & 0x00FFFFFF;

    SetPosition(GetPosition() - 1);
    byteOrder = orig;

    return returnVal;
}

i32 BaseIO::ReadInt32()
{
    return static_cast<i32>(ReadDword());
}

u32 BaseIO::ReadDword()
{
    u32 toReturn;
    ReadBytes(reinterpret_cast<u8*>(&toReturn), 4);

    if (byteOrder == EndianType::Big)
        toReturn = ByteOrder::Swap(toReturn);

    return toReturn;
}

i64 BaseIO::ReadInt64()
{
    return static_cast<i64>(ReadUInt64());
}

u64 BaseIO::ReadUInt64()
{
    u64 toReturn;
    ReadBytes(reinterpret_cast<u8*>(&toReturn), 8);

    if (byteOrder == EndianType::Big)
        toReturn = ByteOrder::Swap(toReturn);

    return toReturn;
}

u64 BaseIO::ReadMultiByte(size_t size)
{
    switch (size)
    {
        case 1:
            return ReadByte();
        case 2:
            return ReadWord();
        case 4:
            return ReadDword();
        case 8:
            return ReadUInt64();
        default:
            throw XboxInternals::Error("BaseIO: Invalid multi-byte size.\n");
    }
}

float BaseIO::ReadFloat()
{
    // ReadDword/UInt64 already apply the file byte order; reinterpret the bits,
    // do not convert the integer value.
    return std::bit_cast<float>(ReadDword());
}

double BaseIO::ReadDouble()
{
    return std::bit_cast<double>(ReadUInt64());
}

std::string BaseIO::ReadString(int len, char nullTerminator, bool forceInclude0, int maxLength)
{
    std::string toReturn;

    // assume it's null terminating
    if (len == -1)
    {
        toReturn = "";
        int i = 1;
        char nextChar;
        while ((nextChar = ReadByte()) != nullTerminator && (forceInclude0 && nextChar != 0) &&
                (i++ <= maxLength))
            toReturn += nextChar;
    }
    else
    {
        toReturn.resize(static_cast<size_t>(len));
        ReadBytes(reinterpret_cast<u8*>(toReturn.data()), static_cast<u32>(len));

        const size_t terminator = toReturn.find('\0');
        if (terminator != std::string::npos)
            toReturn.resize(terminator);
    }

    return toReturn;
}

std::wstring BaseIO::ReadWString(int len)
{
    std::wstring toReturn;

    // assume it's null terminating
    if (len == -1)
    {
        toReturn = L"";
        wchar_t nextChar;
        while ((nextChar = ReadWord()) != 0)
            toReturn += nextChar;
    }
    else
    {
        for (int i = 0; i < len; i++)
        {
            wchar_t c = static_cast<wchar_t>(ReadWord());
            if (c != 0)
                toReturn += c;
            else
                break;
        }
    }

    return toReturn;
}

void BaseIO::Write(u8 b)
{
    WriteBytes(&b, 1);
}

void BaseIO::Write(u16 w)
{
    if (byteOrder == EndianType::Big)
        w = ByteOrder::Swap(w);
    WriteBytes(reinterpret_cast<u8*>(&w), 2);
}

void BaseIO::WriteInt24(u32 value, EndianType et)
{
    // the top byte would be dropped without a word
    if (value > 0xFFFFFF)
        throw XboxInternals::Error("BaseIO: Value does not fit in 24 bits.\n");

    EndianType orig = byteOrder;
    if(et != EndianType::Default)
        byteOrder = et;

    if(byteOrder == EndianType::Big)
    {
        value <<= 8;
        value = ByteOrder::Swap(value);
    }
    WriteBytes(reinterpret_cast<u8*>(&value), 3);

    byteOrder = orig;
}

void BaseIO::Write(u32 dw)
{
    if (byteOrder == EndianType::Big)
        dw = ByteOrder::Swap(dw);
    WriteBytes(reinterpret_cast<u8*>(&dw), 4);
}

void BaseIO::Write(u64 qw)
{
    if (byteOrder == EndianType::Big)
        qw = ByteOrder::Swap(qw);
    WriteBytes(reinterpret_cast<u8*>(&qw), 8);
}

void BaseIO::Write(std::string s, int forceLen, bool nullTerminating, u8 nullTerminator)
{
    // A string longer than its fixed-length field would overwrite whatever
    // follows the field.
    if (forceLen > 0 && s.size() > static_cast<size_t>(forceLen))
        throw XboxInternals::Error("BaseIO: The string is longer than its field.");

    WriteBytes(reinterpret_cast<u8*>(s.data()),
            XboxInternals::Narrow<u32>(s.length() + (nullTerminating ? 1 : 0), "BaseIO: The string length"));

    if (forceLen > 0)
    {
        for (size_t i = s.size(); i < static_cast<size_t>(forceLen); i++)
            Write(nullTerminator);
    }
}

void BaseIO::Write(std::wstring ws, bool nullTerminating)
{
    for (wchar_t c : ws)
    {
        u32 codepoint = static_cast<u32>(c);

        if (sizeof(wchar_t) == 2 || codepoint <= 0xFFFF)
        {
            Write(static_cast<u16>(codepoint));
        }
        else
        {
            // Encode supplementary characters as a UTF-16 surrogate pair.
            codepoint -= 0x10000;
            Write(static_cast<u16>(0xD800 + (codepoint >> 10)));
            Write(static_cast<u16>(0xDC00 + (codepoint & 0x3FF)));
        }
    }

    if (nullTerminating)
        Write(static_cast<u16>(0));
}

void BaseIO::Write(u8 *buffer, u32 len)
{
    WriteBytes(buffer, len);
}

void BaseIO::SwapEndian()
{
    if (byteOrder == EndianType::Little)
        byteOrder = EndianType::Big;
    else
        byteOrder = EndianType::Little;
}

} // namespace XboxInternals
