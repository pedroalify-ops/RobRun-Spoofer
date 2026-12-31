#include <ntifs.h>
#include <stdarg.h>
#include "log.h"







 
void Log::Print(const char* text, ...)
{
	va_list(args);
	va_start(args, text);

	vDbgPrintExWithPrefix("[mutante] ", 0, 0, text, args);

	va_end(args);
}