// Out-of-line parts of the UE Core stand-in (see CoreMinimal.h).
#include "CoreMinimal.h"
#include "SpudPropertyUtil.h"
#include <cstdarg>

void UeShimFatal(const char* What, const char* File, int Line)
{
	fprintf(stderr, "Fatal error: %s (%s:%d)\n", What, File, Line);
	abort();
}

void UeShimLog(FLogCategoryShim& Cat, int Verbosity, const char* Fmt, ...)
{
	if (Verbosity != ELogVerbosity::Fatal)
		return;
	char Buf[1024];
	va_list Args;
	va_start(Args, Fmt);
	vsnprintf(Buf, sizeof(Buf), Fmt, Args);
	va_end(Args);
	fprintf(stderr, "%s: Fatal error: %s\n", Cat.Name, Buf);
	abort();
}

FString FString::Printf(const char* Fmt, ...)
{
	va_list Args;
	va_start(Args, Fmt);
	va_list Copy;
	va_copy(Copy, Args);
	int N = vsnprintf(nullptr, 0, Fmt, Copy);
	va_end(Copy);
	std::string Out(N > 0 ? N : 0, '\0');
	if (N > 0)
		vsnprintf(&Out[0], N + 1, Fmt, Args);
	va_end(Args);
	return FString(Out);
}

// UE FString serialization: int32 SaveNum = characters incl. the NUL terminator; a negative SaveNum
// means -SaveNum UTF-16 code units follow, otherwise SaveNum ANSI bytes. The shim keeps strings as
// bytes and narrows UTF-16 units (non-ASCII becomes '?').
FArchive& operator<<(FArchive& Ar, FString& Str)
{
	if (Ar.IsLoading())
	{
		int32 SaveNum = 0;
		Ar << SaveNum;
		if (Ar.IsError())
			return Ar;
		const bool bUnicode = SaveNum < 0;
		if (SaveNum == INT32_MIN) { Ar.SetError(); return Ar; }
		if (bUnicode)
			SaveNum = -SaveNum;
		const int64 Bytes = (int64)SaveNum * (bUnicode ? 2 : 1);
		if (Bytes > Ar.Remaining()) { Ar.SetError(); return Ar; }
		std::string Out;
		if (bUnicode)
		{
			std::vector<uint16> W(SaveNum);
			Ar.Serialize(W.data(), Bytes);
			for (uint16 C : W) Out.push_back(C < 0x80 ? (char)C : '?');
		}
		else
		{
			Out.resize(SaveNum);
			Ar.Serialize(&Out[0], SaveNum);
		}
		// Drop the terminator (and anything after an embedded NUL, as TCHAR* semantics would)
		Out.resize(strlen(Out.c_str()));
		Str.S = Out;
	}
	else
	{
		int32 SaveNum = Str.S.empty() ? 0 : (int32)Str.S.size() + 1;
		Ar << SaveNum;
		if (SaveNum)
			Ar.Serialize(const_cast<char*>(Str.S.c_str()), SaveNum);
	}
	return Ar;
}

// FText: int32 Flags, int8 HistoryType. None (-1): bool bHasCultureInvariantString [+ FString].
// Base (0): Namespace, Key, SourceString. The engine's other history types (formatted/number/date
// texts) need the localization system; the shim flags them as an archive error.
FArchive& operator<<(FArchive& Ar, FText& T)
{
	Ar << T.Flags;
	Ar << T.HistoryType;
	if (Ar.IsLoading())
	{
		T.Namespace = T.Key = T.Source = FString();
		if (T.HistoryType == -1)
		{
			bool bHas = false;
			Ar << bHas;
			if (bHas)
				Ar << T.Source;
		}
		else if (T.HistoryType == 0)
		{
			Ar << T.Namespace << T.Key << T.Source;
		}
		else
		{
			Ar.SetError();
		}
	}
	else
	{
		if (T.HistoryType == 0)
		{
			Ar << T.Namespace << T.Key << T.Source;
		}
		else
		{
			bool bHas = !T.Source.IsEmpty();
			Ar << bHas;
			if (bHas)
				Ar << T.Source;
		}
	}
	return Ar;
}

FString FGuid::ToString(EGuidFormats Fmt) const
{
	if (Fmt == EGuidFormats::DigitsWithHyphens)
		return FString::Printf("%08X-%04X-%04X-%04X-%04X%08X", A, B >> 16, B & 0xFFFF, C >> 16, C & 0xFFFF, D);
	return FString::Printf("%08X%08X%08X%08X", A, B, C, D);
}

FString FDateTime::ToIso8601() const
{
	return FString::Printf("%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", Year, Month, Day, Hour, Minute, Second, Millisecond);
}

bool FDateTime::ParseIso8601(const TCHAR* In, FDateTime& Out)
{
	FDateTime D;
	int N = sscanf(In, "%4d-%2d-%2dT%2d:%2d:%2d.%3d", &D.Year, &D.Month, &D.Day, &D.Hour, &D.Minute, &D.Second, &D.Millisecond);
	if (N < 3 || D.Month < 1 || D.Month > 12 || D.Day < 1 || D.Day > 31 || D.Hour < 0 || D.Hour > 23 ||
		D.Minute < 0 || D.Minute > 59 || D.Second < 0 || D.Second > 59)
		return false;
	Out = D;
	return true;
}

FString FProperty::GetNameCPP() const { UeShimFatal("FProperty needs UObject reflection", __FILE__, __LINE__); }

IFileManager& IFileManager::Get()
{
	static IFileManager Mgr;
	return Mgr;
}

namespace SpudPropertyUtil
{
	FString GetClassName(const UClass*) { UeShimFatal("SpudPropertyUtil needs UObject reflection", __FILE__, __LINE__); }
	bool StoredClassDefMatchesRuntime(const FSpudClassDef&, const UClass*, const FSpudClassMetadata&)
	{
		UeShimFatal("SpudPropertyUtil needs UObject reflection", __FILE__, __LINE__);
	}
}
