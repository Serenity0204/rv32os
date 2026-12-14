#include "Format.hpp"

namespace klib
{
    namespace
    {
        // bounded output that still counts what does not fit
        struct Output
        {
            char* buffer;
            size_t size;
            size_t written;

            inline void put(char c)
            {
                if (this->written + 1 < this->size) this->buffer[this->written] = c;
                this->written++;
            }
        };

        struct Spec
        {
            bool left = false;
            bool zero = false;
            int width = 0;
        };

        void putPadding(Output& out, char pad, int count)
        {
            for (int i = 0; i < count; ++i) out.put(pad);
        }

        void putText(Output& out, const char* text, size_t length, const Spec& spec)
        {
            int padding = spec.width - static_cast<int>(length);
            if (!spec.left) putPadding(out, ' ', padding);
            for (size_t i = 0; i < length; ++i) out.put(text[i]);
            if (spec.left) putPadding(out, ' ', padding);
        }

        void putNumber(Output& out, unsigned long long magnitude, bool negative, unsigned int base, bool upper, const char* prefix, const Spec& spec)
        {
            const char* digitSet = upper ? "0123456789ABCDEF" : "0123456789abcdef";
            char digits[24];
            int count = 0;
            do
            {
                digits[count++] = digitSet[magnitude % base];
                magnitude /= base;
            } while (magnitude != 0);

            int prefixLength = 0;
            while (prefix[prefixLength] != '\0') prefixLength++;
            int length = count + prefixLength + (negative ? 1 : 0);
            int padding = spec.width - length;

            // zero padding goes between the sign and the digits, never on the right
            if (!spec.left && !spec.zero) putPadding(out, ' ', padding);
            if (negative) out.put('-');
            for (int i = 0; i < prefixLength; ++i) out.put(prefix[i]);
            if (!spec.left && spec.zero) putPadding(out, '0', padding);
            while (count > 0) out.put(digits[--count]);
            if (spec.left) putPadding(out, ' ', padding);
        }

        PrintSink printSink = nullptr;
    }

    int kvsnprintf(char* buffer, size_t size, const char* format, va_list args)
    {
        Output out = {buffer, size, 0};

        for (const char* p = format; *p != '\0'; ++p)
        {
            if (*p != '%')
            {
                out.put(*p);
                continue;
            }
            p++;

            Spec spec;
            for (;; ++p)
            {
                if (*p == '-') spec.left = true;
                else if (*p == '0') spec.zero = true;
                else break;
            }
            while (*p >= '0' && *p <= '9') spec.width = spec.width * 10 + (*p++ - '0');

            // 0 = int, 1 = long, 2 = long long, 3 = size_t
            int lengthMod = 0;
            if (*p == 'z')
            {
                lengthMod = 3;
                p++;
            }
            while (*p == 'l' && lengthMod < 2)
            {
                lengthMod++;
                p++;
            }

            switch (*p)
            {
            case 'd':
            case 'i':
            {
                long long value = 0;
                if (lengthMod == 0) value = va_arg(args, int);
                else if (lengthMod == 1) value = va_arg(args, long);
                else if (lengthMod == 2) value = va_arg(args, long long);
                else value = static_cast<long long>(va_arg(args, size_t));
                bool negative = value < 0;
                unsigned long long magnitude = negative ? 0ULL - static_cast<unsigned long long>(value) : static_cast<unsigned long long>(value);
                putNumber(out, magnitude, negative, 10, false, "", spec);
                break;
            }
            case 'u':
            case 'x':
            case 'X':
            {
                unsigned long long value = 0;
                if (lengthMod == 0) value = va_arg(args, unsigned int);
                else if (lengthMod == 1) value = va_arg(args, unsigned long);
                else if (lengthMod == 2) value = va_arg(args, unsigned long long);
                else value = va_arg(args, size_t);
                unsigned int base = (*p == 'u') ? 10 : 16;
                putNumber(out, value, false, base, *p == 'X', "", spec);
                break;
            }
            case 'p':
            {
                void* pointer = va_arg(args, void*);
                putNumber(out, reinterpret_cast<uintptr_t>(pointer), false, 16, false, "0x", spec);
                break;
            }
            case 's':
            {
                const char* text = va_arg(args, const char*);
                if (text == nullptr) text = "(null)";
                size_t length = 0;
                while (text[length] != '\0') length++;
                putText(out, text, length, spec);
                break;
            }
            case 'c':
            {
                char c = static_cast<char>(va_arg(args, int));
                putText(out, &c, 1, spec);
                break;
            }
            case '%':
                out.put('%');
                break;
            case '\0':
                // a lone '%' at the end
                p--;
                break;
            default:
                // unknown conversion, printed as is
                out.put('%');
                out.put(*p);
                break;
            }
        }

        if (out.size > 0) out.buffer[(out.written < out.size) ? out.written : out.size - 1] = '\0';
        return static_cast<int>(out.written);
    }

    int ksnprintf(char* buffer, size_t size, const char* format, ...)
    {
        va_list args;
        va_start(args, format);
        int length = kvsnprintf(buffer, size, format, args);
        va_end(args);
        return length;
    }

    static String vformat(const char* format, va_list args)
    {
        // most messages fit the stack buffer, longer ones are printed again into a heap buffer
        char small[256];
        va_list again;
        va_copy(again, args);
        int length = kvsnprintf(small, sizeof(small), format, args);
        if (length < 0)
        {
            va_end(again);
            return String();
        }
        if (static_cast<size_t>(length) < sizeof(small))
        {
            va_end(again);
            return String(small, static_cast<size_t>(length));
        }

        char* large = new char[static_cast<size_t>(length) + 1];
        kvsnprintf(large, static_cast<size_t>(length) + 1, format, again);
        va_end(again);
        String result(large, static_cast<size_t>(length));
        delete[] large;
        return result;
    }

    String format(const char* format, ...)
    {
        va_list args;
        va_start(args, format);
        String result = vformat(format, args);
        va_end(args);
        return result;
    }

    void setPrintSink(PrintSink sink)
    {
        printSink = sink;
    }

    int kprintf(const char* format, ...)
    {
        va_list args;
        va_start(args, format);
        String text = vformat(format, args);
        va_end(args);
        if (printSink != nullptr) printSink(text.c_str(), text.size());
        return static_cast<int>(text.size());
    }

    String toString(int value)
    {
        return format("%d", value);
    }

    String toString(unsigned int value)
    {
        return format("%u", value);
    }

    String toString(long value)
    {
        return format("%ld", value);
    }

    String toString(unsigned long value)
    {
        return format("%lu", value);
    }

    String toString(long long value)
    {
        return format("%lld", value);
    }

    String toString(unsigned long long value)
    {
        return format("%llu", value);
    }

    String toHex(uint32_t value)
    {
        return format("0x%x", static_cast<unsigned int>(value));
    }
}
