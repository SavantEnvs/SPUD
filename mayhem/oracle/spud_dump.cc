// Known-answer tool for mayhem/test.sh: parses a SPUD save file with upstream's reader and prints
// everything it loaded, so test.sh can diff the result against committed expected output.
//   spud_dump <file>             full load (FSpudSaveData::ReadFromArchive), dump all chunks
//   spud_dump --info <file>      header only (FSpudSaveData::ReadSaveInfoFromArchive)
//   spud_dump --make-seeds <dir> write the sample saves (built with upstream's writer) used as seeds
//   spud_dump --roundtrip        build a save, write it, read it back, re-write: dump + byte compare
#include "SpudData.h"
#include <cstdio>
#include <fstream>
#include <iterator>

static void DumpMeta(const char* Ind, const FSpudClassMetadata& M)
{
	printf("%smeta: userversion=%d classes=%d props=%d classdefs=%d\n", Ind, M.UserDataModelVersion.Version,
		M.ClassNameIndex.UniqueValues.Num(), M.PropertyNameIndex.UniqueValues.Num(), M.ClassDefinitions.Values.Num());
	for (int32 i = 0; i < M.ClassNameIndex.UniqueValues.Num(); ++i)
		printf("%s  classname[%d]=%s\n", Ind, i, *M.ClassNameIndex.UniqueValues[i]);
	for (int32 i = 0; i < M.PropertyNameIndex.UniqueValues.Num(); ++i)
		printf("%s  propname[%d]=%s\n", Ind, i, *M.PropertyNameIndex.UniqueValues[i]);
	for (auto& Def : M.ClassDefinitions.Values)
	{
		printf("%s  classdef %s:", Ind, *Def->ClassName);
		for (auto& P : Def->Properties)
			printf(" (%u,%d,0x%x)", P.PropertyID, (int)P.PrefixID, P.DataType);
		printf("\n");
	}
}

static void DumpBytes(const char* What, const TArray<uint8>& B)
{
	unsigned Sum = 0;
	for (uint8 C : B) Sum = Sum * 31 + C;
	printf(" %s=%d/%08x", What, B.Num(), Sum);
}

static void DumpObj(const char* Ind, const char* Kind, const FString& Key, const FSpudObjectData& O)
{
	printf("%s%s %s class=%u", Ind, Kind, *Key, O.ClassID);
	DumpBytes("core", O.CoreData.Data);
	DumpBytes("props", O.Properties.Data);
	DumpBytes("custom", O.CustomData.Data);
	printf(" offsets=");
	for (uint32 Off : O.Properties.PropertyOffsets) printf("%u,", Off);
	printf("\n");
}

static void DumpInfo(const FSpudSaveInfo& I)
{
	printf("info: version=%u title='%s' timestamp=%s", I.SystemVersion, *I.Title.ToString(), *I.Timestamp.ToIso8601());
	DumpBytes("screenshot", I.Screenshot.ImageData);
	printf("\n");
	printf("custominfo:");
	for (int32 i = 0; i < I.CustomInfo.PropertyNames.Num(); ++i)
		printf(" %s@%u", *I.CustomInfo.PropertyNames[i], I.CustomInfo.PropertyOffsets.IsValidIndex(i) ? I.CustomInfo.PropertyOffsets[i] : 0);
	DumpBytes("data", I.CustomInfo.PropertyData);
	printf("\n");
}

static void Dump(FSpudSaveData& S)
{
	DumpInfo(S.Info);
	printf("global: level='%s'\n", *S.GlobalData.CurrentLevel);
	DumpMeta("  ", S.GlobalData.Metadata);
	for (auto& KV : S.GlobalData.Objects.Contents)
		DumpObj("  ", "object", KV.Key, KV.Value);
	printf("levels: %d\n", S.LevelDataMap.Num());
	for (auto& KV : S.LevelDataMap)
	{
		auto& L = *KV.Value;
		printf("level '%s' loaded=%d\n", *L.Name, L.IsLoaded() ? 1 : 0);
		DumpMeta("  ", L.Metadata);
		for (auto& A : L.LevelActors.Contents) DumpObj("  ", "actor", A.Key, A.Value);
		for (auto& A : L.SpawnedActors.Contents) DumpObj("  ", "spawned", A.Key, A.Value);
		for (auto& D : L.DestroyedActors.Values) printf("  destroyed %s\n", *D->Name);
	}
}

static bool ReadFile(const char* Path, TArray<uint8>& Out)
{
	std::ifstream F(Path, std::ios::binary);
	if (!F) return false;
	std::vector<char> B((std::istreambuf_iterator<char>(F)), std::istreambuf_iterator<char>());
	Out.SetNum((int32)B.size());
	if (!B.empty()) memcpy(Out.GetData(), B.data(), B.size());
	return true;
}

static TArray<uint8> Bytes(const char* S, size_t N)
{
	TArray<uint8> B;
	for (size_t i = 0; i < N; ++i) B.Add((uint8)S[i]);
	return B;
}
#define BYTES(lit) Bytes(lit, sizeof(lit) - 1)

static void FillObject(FSpudObjectData& O, uint32 ClassID, const TArray<uint8>& Core, const TArray<uint8>& Props, const TArray<uint8>& Custom)
{
	O.ClassID = ClassID;
	O.CoreData.Data = Core;
	O.Properties.Data = Props;
	O.Properties.PropertyOffsets = {0, 4, 8};
	O.CustomData.Data = Custom;
}

static void FillMeta(FSpudClassMetadata& M, const char* ClassA, const char* ClassB)
{
	auto A = M.FindOrAddClassDef(ClassA);
	A->AddProperty(M.FindOrAddPropertyIDFromName("Health"), SPUDDATA_PREFIXID_NONE, ESST_Float);
	A->AddProperty(M.FindOrAddPropertyIDFromName("Inventory"), SPUDDATA_PREFIXID_NONE, ESST_ArrayOf | ESST_Name);
	auto B = M.FindOrAddClassDef(ClassB);
	B->AddProperty(M.FindOrAddPropertyIDFromName("Open"), M.FindOrAddPrefixID("State"), ESST_UInt8);
}

static void BuildSave(FSpudSaveData& S, bool bFull)
{
	S.Info.Title = FText::FromString(bFull ? "Chapter 2: The Mill" : "Quick save");
	FDateTime::ParseIso8601("2024-03-09T17:45:12.250Z", S.Info.Timestamp);
	S.GlobalData.CurrentLevel = bFull ? "MillMap" : "StartMap";
	if (!bFull)
		return;
	S.Info.Screenshot.ImageData = BYTES("\x89PNG\r\n\x1a\nfake-image");
	S.Info.CustomInfo.PropertyNames = {FString("Difficulty"), FString("PlayTime")};
	S.Info.CustomInfo.PropertyOffsets = {0, 4};
	S.Info.CustomInfo.PropertyData = BYTES("\x02\x00\x00\x00\x10\x0e\x00\x00");
	FillMeta(S.GlobalData.Metadata, "BP_GameInstance_C", "BP_Quest_C");
	auto& G = S.GlobalData.Objects.Contents.FindOrAdd("GameInstance");
	G.Name = "GameInstance";
	FillObject(G, 0, TArray<uint8>(), BYTES("\x64\x00\x00\x00" "abcdEFGH"), BYTES("cust"));
	for (const char* LevelName : {"MillMap", "Cellar"})
	{
		auto L = S.CreateLevelData(LevelName);
		FillMeta(L->Metadata, "BP_Door_C", "BP_Chest_C");
		auto& A = L->LevelActors.Contents.FindOrAdd("Door_12");
		A.Name = "Door_12";
		FillObject(A, 0, BYTES("transform-bytes"), BYTES("\x01\x00\x00\x00\x02\x00\x00\x00\x03\x00\x00\x00"), TArray<uint8>());
		FSpudSpawnedActorData Sp;
		Sp.Guid = FGuid(0x01234567, 0x89abcdef, 0x0badf00d, 0xdeadbeef);
		FillObject(Sp, 1, BYTES("spawned-core"), BYTES("\x05\x00\x00\x00\x06\x00\x00\x00\x07\x00\x00\x00"), BYTES("spawned-custom"));
		L->SpawnedActors.Contents.Add(Sp.Key(), Sp);
		L->DestroyedActors.Add("Barrel_3");
	}
}

static TArray<uint8> Write(FSpudSaveData& S)
{
	TArray<uint8> Out;
	FMemoryWriter W(Out);
	FSpudChunkedDataArchive Ar(W);
	S.PrepareForWrite();
	S.WriteToArchive(Ar, FString());
	return Out;
}

static void Load(const TArray<uint8>& In, FSpudSaveData& S)
{
	FMemoryReader R(In);
	FSpudChunkedDataArchive Ar(R);
	S.ReadFromArchive(Ar, true, FString());
	printf("archive: read=%lld/%d error=%d\n", (long long)R.Tell(), In.Num(), R.IsError() ? 1 : 0);
}

int main(int argc, char** argv)
{
	if (argc == 3 && !strcmp(argv[1], "--make-seeds"))
	{
		FSpudSaveData Full, Mini;
		BuildSave(Full, true);
		BuildSave(Mini, false);
		const std::string Dir = argv[2];
		const std::pair<std::string, TArray<uint8>> Files[] = {{"full.sav", Write(Full)}, {"minimal.sav", Write(Mini)}};
		for (auto& P : Files)
		{
			std::ofstream F(Dir + "/" + P.first, std::ios::binary);
			F.write((const char*)P.second.GetData(), P.second.Num());
		}
		return 0;
	}
	if (argc == 2 && !strcmp(argv[1], "--roundtrip"))
	{
		FSpudSaveData Orig, Back;
		BuildSave(Orig, true);
		TArray<uint8> First = Write(Orig);
		Load(First, Back);
		Dump(Back);
		TArray<uint8> Second = Write(Back);
		const bool Same = First.Num() == Second.Num() && !memcmp(First.GetData(), Second.GetData(), First.Num());
		printf("roundtrip: %d bytes, rewrite %s\n", First.Num(), Same ? "identical" : "DIFFERS");
		return Same ? 0 : 1;
	}
	if (argc == 3 && !strcmp(argv[1], "--info"))
	{
		TArray<uint8> In;
		if (!ReadFile(argv[2], In)) { fprintf(stderr, "cannot read %s\n", argv[2]); return 2; }
		FMemoryReader R(In);
		FSpudChunkedDataArchive Ar(R);
		FSpudSaveInfo Info;
		const bool Ok = FSpudSaveData::ReadSaveInfoFromArchive(Ar, Info);
		printf("saveinfo: ok=%d\n", Ok ? 1 : 0);
		if (Ok) DumpInfo(Info);
		return 0;
	}
	if (argc == 2)
	{
		TArray<uint8> In;
		if (!ReadFile(argv[1], In)) { fprintf(stderr, "cannot read %s\n", argv[1]); return 2; }
		FSpudSaveData S;
		Load(In, S);
		Dump(S);
		return 0;
	}
	fprintf(stderr, "usage: spud_dump [--info] <file> | --make-seeds <dir> | --roundtrip\n");
	return 2;
}
