// Fuzz SPUD's save-header read: FSpudSaveData::ReadSaveInfoFromArchive parses the SAVE/INFO chunks
// (title, timestamp, screenshot, custom info) of every save file when the game lists its save slots
// (USpudState::LoadSaveInfoFromArchive, reached from USpudSubsystem::RefreshSaveGameList).
#include "SpudData.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* Data, size_t Size)
{
	FMemoryReader Reader(Data, (int64)Size);
	FSpudChunkedDataArchive ChunkedAr(Reader);
	FSpudSaveInfo Info;
	FSpudSaveData::ReadSaveInfoFromArchive(ChunkedAr, Info);
	return 0;
}
