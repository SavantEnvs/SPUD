// Minimal stand-in for the Unreal Engine Core module, just enough to compile SPUD's save-file
// reader/writer (Source/SPUD/Private/SpudData.cpp, unmodified) outside the engine.
//
// Unreal Engine is not redistributable or publicly fetchable (EpicGames/UnrealEngine is private and
// behind the Epic EULA), so it cannot be cached under /opt/toolchains/deps. This header models the
// engine semantics SpudData.cpp relies on:
//   * FArchive / FArchiveProxy / FMemoryReader / FMemoryWriter: byte-exact UE serialization of
//     integers, bool (as uint32), FString (int32 length incl. NUL; negative = UTF-16), TArray (int32
//     count + elements), FGuid (4 x uint32), FText (flags + history type, Base/None histories).
//     A read past the end sets the archive error flag and leaves the destination untouched, like
//     FMemoryReader::Serialize.
//   * check()/checkf()/TArray range checks abort, as in a UE Development build.
//   * UE_LOG(..., Fatal, ...) aborts, like the engine's fatal-error path; other verbosities are dropped.
// One deliberate deviation: loading a TArray/FString whose stored element count is larger than the
// bytes left in the archive sets the archive error instead of attempting the allocation (stands in for
// FArchive's max-serialize-size guard; otherwise every input would be an out-of-memory report).
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <list>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <functional>

typedef uint8_t uint8;
typedef uint16_t uint16;
typedef uint32_t uint32;
typedef uint64_t uint64;
typedef int8_t int8;
typedef int16_t int16;
typedef int32_t int32;
typedef int64_t int64;
typedef char TCHAR;
typedef char ANSICHAR;

#define TEXT(x) x
#define SPUD_API
#define MAX_int32 0x7fffffff

[[noreturn]] void UeShimFatal(const char* What, const char* File, int Line);

#define check(expr) { if (!(expr)) UeShimFatal("check failed: " #expr, __FILE__, __LINE__); }
#define checkf(expr, ...) { if (!(expr)) UeShimFatal("checkf failed: " #expr, __FILE__, __LINE__); }
#define checkSlow(expr)
#define verify(expr) { if (!(expr)) UeShimFatal("verify failed: " #expr, __FILE__, __LINE__); }

// Logging --------------------------------------------------------------------------------------
namespace ELogVerbosity { enum Type { NoLogging, Fatal, Error, Warning, Display, Log, Verbose, VeryVerbose }; }
using ELogVerbosity::Fatal; using ELogVerbosity::Error; using ELogVerbosity::Warning;
using ELogVerbosity::Display; using ELogVerbosity::Log; using ELogVerbosity::Verbose;
using ELogVerbosity::VeryVerbose;
struct FLogCategoryShim { const char* Name; };
#define DECLARE_LOG_CATEGORY_EXTERN(Cat, Def, Comp) extern FLogCategoryShim Cat;
#define DEFINE_LOG_CATEGORY(Cat) FLogCategoryShim Cat{#Cat};
void UeShimLog(FLogCategoryShim& Cat, int Verbosity, const char* Fmt, ...);
#define UE_LOG(Cat, Verb, ...) { UeShimLog(Cat, ELogVerbosity::Verb, __VA_ARGS__); }

// FString --------------------------------------------------------------------------------------
class FString
{
public:
	std::string S;
	FString() {}
	FString(const char* In) : S(In ? In : "") {}
	FString(const std::string& In) : S(In) {}
	FString(int32 Count, const char* In) : S(In, In + (Count > 0 ? Count : 0)) {}
	const TCHAR* operator*() const { return S.c_str(); }
	bool IsEmpty() const { return S.empty(); }
	int32 Len() const { return (int32)S.size(); }
	bool operator==(const FString& O) const { return S == O.S; }
	bool operator!=(const FString& O) const { return S != O.S; }
	bool operator<(const FString& O) const { return S < O.S; }
	FString& operator=(const char* In) { S = In ? In : ""; return *this; }
	FString operator+(const FString& O) const { return FString(S + O.S); }
	static FString Printf(const char* Fmt, ...);
};
namespace std { template <> struct hash<FString> { size_t operator()(const FString& F) const { return hash<string>()(F.S); } }; }

// TArray ---------------------------------------------------------------------------------------
template <typename T>
class TArray
{
public:
	std::vector<T> V;
	TArray() {}
	TArray(std::initializer_list<T> L) : V(L) {}
	int32 Num() const { return (int32)V.size(); }
	bool IsValidIndex(int64 I) const { return I >= 0 && I < (int64)V.size(); }
	T& operator[](int64 I) { RangeCheck(I); return V[I]; }
	const T& operator[](int64 I) const { RangeCheck(I); return V[I]; }
	void RangeCheck(int64 I) const { if (!IsValidIndex(I)) UeShimFatal("TArray index out of bounds", __FILE__, __LINE__); }
	int32 Add(const T& Item) { V.push_back(Item); return (int32)V.size() - 1; }
	int32 Add(T&& Item) { V.push_back(std::move(Item)); return (int32)V.size() - 1; }
	void Empty(int32 Slack = 0) { V.clear(); V.shrink_to_fit(); if (Slack > 0) V.reserve(Slack); }
	void Reset() { V.clear(); }
	void SetNum(int32 N) { check(N >= 0); V.resize(N); }
	void SetNumUninitialized(int32 N) { SetNum(N); }
	T* GetData() { return V.data(); }
	const T* GetData() const { return V.data(); }
	typename std::vector<T>::iterator begin() { return V.begin(); }
	typename std::vector<T>::iterator end() { return V.end(); }
	typename std::vector<T>::const_iterator begin() const { return V.begin(); }
	typename std::vector<T>::const_iterator end() const { return V.end(); }
};

// TMap (insertion-ordered, Add replaces) -------------------------------------------------------
template <typename K, typename V>
struct TPair { K Key; V Value; };

template <typename K, typename V>
class TMap
{
	typedef std::list<TPair<K, V>> ListT;
	ListT Items;
	std::unordered_map<K, typename ListT::iterator> Index;
public:
	TMap() {}
	TMap(const TMap& O) { for (auto& P : O.Items) Add(P.Key, P.Value); }
	TMap& operator=(const TMap& O) { if (this != &O) { Empty(); for (auto& P : O.Items) Add(P.Key, P.Value); } return *this; }
	V& Add(const K& Key, const V& Val)
	{
		auto It = Index.find(Key);
		if (It != Index.end()) { It->second->Value = Val; return It->second->Value; }
		Items.push_back(TPair<K, V>{Key, Val});
		auto L = std::prev(Items.end());
		Index.emplace(Key, L);
		return L->Value;
	}
	V* Find(const K& Key) { auto It = Index.find(Key); return It == Index.end() ? nullptr : &It->second->Value; }
	const V* Find(const K& Key) const { auto It = Index.find(Key); return It == Index.end() ? nullptr : &It->second->Value; }
	V& FindOrAdd(const K& Key) { if (V* P = Find(Key)) return *P; return Add(Key, V()); }
	V& FindChecked(const K& Key) { V* P = Find(Key); check(P != nullptr); return *P; }
	int32 Remove(const K& Key) { auto It = Index.find(Key); if (It == Index.end()) return 0; Items.erase(It->second); Index.erase(It); return 1; }
	bool RemoveAndCopyValue(const K& Key, V& Out) { V* P = Find(Key); if (!P) return false; Out = *P; Remove(Key); return true; }
	bool Contains(const K& Key) const { return Index.count(Key) != 0; }
	void Empty() { Index.clear(); Items.clear(); }
	int32 Num() const { return (int32)Items.size(); }
	typename ListT::iterator begin() { return Items.begin(); }
	typename ListT::iterator end() { return Items.end(); }
	typename ListT::const_iterator begin() const { return Items.begin(); }
	typename ListT::const_iterator end() const { return Items.end(); }
};

// Smart pointers -------------------------------------------------------------------------------
enum class ESPMode { NotThreadSafe, ThreadSafe };
template <typename T, ESPMode Mode = ESPMode::ThreadSafe>
class TSharedPtr : public std::shared_ptr<T>
{
public:
	TSharedPtr() {}
	TSharedPtr(std::nullptr_t) {}
	explicit TSharedPtr(T* P) : std::shared_ptr<T>(P) {}
	template <typename U, ESPMode M2> TSharedPtr(const TSharedPtr<U, M2>& O) : std::shared_ptr<T>(O) {}
	TSharedPtr(const std::shared_ptr<T>& O) : std::shared_ptr<T>(O) {}
	bool IsValid() const { return this->get() != nullptr; }
	T* Get() const { return this->get(); }
};
template <typename T> TSharedPtr<T> MakeShareable(T* P) { return TSharedPtr<T>(P); }
template <typename T>
class TUniquePtr : public std::unique_ptr<T>
{
public:
	TUniquePtr() {}
	explicit TUniquePtr(T* P) : std::unique_ptr<T>(P) {}
	T* Get() const { return this->get(); }
};

// Threading ------------------------------------------------------------------------------------
typedef std::recursive_mutex FCriticalSection;
class FScopeLock
{
	FCriticalSection* M;
public:
	explicit FScopeLock(FCriticalSection* In) : M(In) { M->lock(); }
	~FScopeLock() { M->unlock(); }
};

// Archives -------------------------------------------------------------------------------------
class FArchive
{
public:
	bool ArIsLoading = false;
	bool ArIsSaving = false;
	bool ArIsError = false;
	virtual ~FArchive() {}
	virtual void Serialize(void* Data, int64 Num) = 0;
	virtual int64 Tell() { return 0; }
	virtual int64 TotalSize() { return 0; }
	virtual void Seek(int64 Pos) {}
	virtual bool Close() { return !IsError(); }
	virtual FString GetArchiveName() const { return FString("FArchive"); }
	virtual bool IsLoading() const { return ArIsLoading; }
	virtual bool IsSaving() const { return ArIsSaving; }
	virtual bool IsError() const { return ArIsError; }
	virtual bool IsCriticalError() const { return false; }
	virtual void SetError() { ArIsError = true; }
	int64 Remaining() { int64 R = TotalSize() - Tell(); return R < 0 ? 0 : R; }

	friend FArchive& operator<<(FArchive& Ar, uint8& V) { Ar.Serialize(&V, 1); return Ar; }
	friend FArchive& operator<<(FArchive& Ar, int8& V) { Ar.Serialize(&V, 1); return Ar; }
	friend FArchive& operator<<(FArchive& Ar, uint16& V) { Ar.Serialize(&V, 2); return Ar; }
	friend FArchive& operator<<(FArchive& Ar, int16& V) { Ar.Serialize(&V, 2); return Ar; }
	friend FArchive& operator<<(FArchive& Ar, uint32& V) { Ar.Serialize(&V, 4); return Ar; }
	friend FArchive& operator<<(FArchive& Ar, int32& V) { Ar.Serialize(&V, 4); return Ar; }
	friend FArchive& operator<<(FArchive& Ar, uint64& V) { Ar.Serialize(&V, 8); return Ar; }
	friend FArchive& operator<<(FArchive& Ar, int64& V) { Ar.Serialize(&V, 8); return Ar; }
	friend FArchive& operator<<(FArchive& Ar, float& V) { Ar.Serialize(&V, 4); return Ar; }
	friend FArchive& operator<<(FArchive& Ar, double& V) { Ar.Serialize(&V, 8); return Ar; }
	friend FArchive& operator<<(FArchive& Ar, bool& V)
	{
		// UE stores bool as a uint32 and flags anything other than 0/1 as corrupt
		uint32 U = V ? 1 : 0;
		Ar << U;
		if (Ar.IsLoading()) { if (U > 1) Ar.SetError(); V = U != 0; }
		return Ar;
	}
};

class FArchiveProxy : public FArchive
{
protected:
	FArchive& InnerArchive;
public:
	explicit FArchiveProxy(FArchive& Inner) : InnerArchive(Inner) {}
	void Serialize(void* Data, int64 Num) override { InnerArchive.Serialize(Data, Num); }
	int64 Tell() override { return InnerArchive.Tell(); }
	int64 TotalSize() override { return InnerArchive.TotalSize(); }
	void Seek(int64 Pos) override { InnerArchive.Seek(Pos); }
	bool Close() override { return InnerArchive.Close(); }
	FString GetArchiveName() const override { return InnerArchive.GetArchiveName(); }
	bool IsLoading() const override { return InnerArchive.IsLoading(); }
	bool IsSaving() const override { return InnerArchive.IsSaving(); }
	bool IsError() const override { return InnerArchive.IsError(); }
	bool IsCriticalError() const override { return InnerArchive.IsCriticalError(); }
	void SetError() override { InnerArchive.SetError(); }
};

class FMemoryReader : public FArchive
{
	const uint8* Bytes;
	int64 Size;
	int64 Offset = 0;
public:
	FMemoryReader(const uint8* InBytes, int64 InSize) : Bytes(InBytes), Size(InSize) { ArIsLoading = true; }
	explicit FMemoryReader(const TArray<uint8>& In, bool bIsPersistent = false) : Bytes(In.GetData()), Size(In.Num()) { ArIsLoading = true; }
	void Serialize(void* Data, int64 Num) override
	{
		if (Num && !IsError())
		{
			if (Num > 0 && Offset >= 0 && Offset + Num <= Size) { memcpy(Data, Bytes + Offset, Num); Offset += Num; }
			else SetError();
		}
	}
	int64 Tell() override { return Offset; }
	int64 TotalSize() override { return Size; }
	void Seek(int64 Pos) override { Offset = Pos; }
	FString GetArchiveName() const override { return FString("FMemoryReader"); }
};

class FMemoryWriter : public FArchive
{
	TArray<uint8>& Bytes;
	int64 Offset = 0;
public:
	explicit FMemoryWriter(TArray<uint8>& Out, bool bIsPersistent = false) : Bytes(Out) { ArIsSaving = true; }
	void Serialize(void* Data, int64 Num) override
	{
		if (Num <= 0) return;
		if (Offset + Num > Bytes.Num()) Bytes.SetNum((int32)(Offset + Num));
		memcpy(Bytes.GetData() + Offset, Data, Num);
		Offset += Num;
	}
	int64 Tell() override { return Offset; }
	int64 TotalSize() override { return Bytes.Num(); }
	void Seek(int64 Pos) override { Offset = Pos; }
	FString GetArchiveName() const override { return FString("FMemoryWriter"); }
};

FArchive& operator<<(FArchive& Ar, FString& Str);

template <typename T>
FArchive& operator<<(FArchive& Ar, TArray<T>& A)
{
	int32 Num = A.Num();
	Ar << Num;
	if (Ar.IsLoading())
	{
		if (Ar.IsError()) return Ar;
		// Negative counts are rejected by UE; counts that cannot fit in the remaining bytes are the shim's
		// stand-in for the max-serialize-size guard (see the header comment).
		if (Num < 0 || (int64)Num > Ar.Remaining()) { Ar.SetError(); return Ar; }
		A.Empty(Num);
		A.SetNum(Num);
		for (int32 i = 0; i < Num && !Ar.IsError(); ++i)
			Ar << A[i];
	}
	else
	{
		for (int32 i = 0; i < Num; ++i)
			Ar << A[i];
	}
	return Ar;
}

// Misc engine types ----------------------------------------------------------------------------
enum class EGuidFormats { Digits, DigitsWithHyphens };
struct FGuid
{
	uint32 A = 0, B = 0, C = 0, D = 0;
	FGuid() {}
	FGuid(uint32 InA, uint32 InB, uint32 InC, uint32 InD) : A(InA), B(InB), C(InC), D(InD) {}
	FString ToString(EGuidFormats Fmt = EGuidFormats::Digits) const;
	friend FArchive& operator<<(FArchive& Ar, FGuid& G) { return Ar << G.A << G.B << G.C << G.D; }
};

class FText
{
public:
	FString Namespace, Key, Source;
	int32 Flags = 0;
	int8 HistoryType = -1;
	FText() {}
	static FText FromString(const FString& S) { FText T; T.Source = S; T.HistoryType = -1; return T; }
	FString ToString() const { return Source; }
	friend FArchive& operator<<(FArchive& Ar, FText& T);
};

struct FDateTime
{
	int64 Ticks = 0;
	int Year = 1, Month = 1, Day = 1, Hour = 0, Minute = 0, Second = 0, Millisecond = 0;
	FString ToIso8601() const;
	static bool ParseIso8601(const TCHAR* In, FDateTime& Out);
};

class UClass;
class FProperty
{
public:
	FString GetNameCPP() const;
};

namespace ENamedThreads { enum Type { AnyThread, GameThread, AnyBackgroundThreadNormalTask }; }

// HAL/FileManager.h, Misc/Paths.h, Async/Async.h ----------------------------------------------
class IFileManager
{
public:
	static IFileManager& Get();
	// The fuzz targets and the oracle only read from memory; file access is never reached and fails.
	FArchive* CreateFileReader(const TCHAR* Filename) { return nullptr; }
	FArchive* CreateFileWriter(const TCHAR* Filename) { return nullptr; }
	void FindFiles(TArray<FString>& Out, const TCHAR* Dir, const TCHAR* Ext) {}
	bool Delete(const TCHAR* Filename, bool = false, bool = false, bool = false) { return false; }
};

struct FPaths
{
	static FString Combine(const FString& A, const FString& B) { return FString(A.S + "/" + B.S); }
};

template <typename F>
void AsyncTask(ENamedThreads::Type, F&& Fn) { Fn(); }
