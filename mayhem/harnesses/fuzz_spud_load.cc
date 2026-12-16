// Fuzz SPUD's full save-game load: the bytes of a .sav file go through FSpudSaveData::ReadFromArchive
// with every level loaded into memory, exactly as USpudState::LoadFromArchive(Ar, true) does
// (SpudState.cpp) when USpudSubsystem::LoadGame opens a save slot. The loaded state is then written
// back out, as the subsystem does on the next save, so the writer runs over parser-produced state.
#include "SpudData.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* Data, size_t Size)
{
	FMemoryReader Reader(Data, (int64)Size);
	FSpudChunkedDataArchive ChunkedAr(Reader);
	FSpudSaveData SaveData;
	SaveData.ReadFromArchive(ChunkedAr, true, FString());

	TArray<uint8> Out;
	FMemoryWriter Writer(Out);
	FSpudChunkedDataArchive OutAr(Writer);
	SaveData.PrepareForWrite();
	SaveData.WriteToArchive(OutAr, FString());
	return 0;
}
