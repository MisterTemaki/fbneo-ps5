// FBNeo PS5: what FBNeo's core takes from its frontend (FBNeo's own frontends define these in src/burner and
// src/intf), for an arcade-only build with no IPS patches, no Neo Geo CD, no netplay and no recordings.
// The paths are set by fe_burn.cpp (burn::Init); the rest are the frontends' neutral values.
//
// SPDX-License-Identifier: MIT

#include "burnint.h"
#include "cd_interface.h"
#include "neocdlist.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

// folders (each ends with '/'), set by burn::Init
TCHAR szAppHiscorePath[MAX_PATH] = "";
TCHAR szAppSamplesPath[MAX_PATH] = "";
TCHAR szAppHDDPath[MAX_PATH] = "";
TCHAR szAppBlendPath[MAX_PATH] = "";
TCHAR szAppEEPROMPath[MAX_PATH] = "";
// (2.7, upstream since) soundtrack packs (burn_ost.cpp) and MAME-style artwork (burn_artwork.cpp): both are off in this
// port (burn::Init), so nothing is read from these
TCHAR szAppOstPath[MAX_PATH] = "";
TCHAR szAppArtworkPath[MAX_PATH] = "";
// (2.7, fbneo-ps5#11) the cheat files' folder, set by burn::Init: FBNeo's cheat loader (src/burner/conc.cpp) reads it
TCHAR szAppCheatsPath[MAX_PATH] = "";

// the driver is running (cheat.cpp), no pause between frames (cps_run.cpp, lowpass2.cpp)
int bDrvOkay = 0;
INT32 bRunPause = 0;
INT32 nInputIntfMouseDivider = 1;

// ROM data files (romdata.cpp) and IPS patches (ips_manager.cpp): not used by this port
RomDataInfo* pRDI = NULL;
BurnRomInfo* pDataRomDesc = NULL;
bool bDoIpsPatch = false;
UINT32 nIpsDrvDefine = 0, nIpsMemExpLen[SND2_ROM + 1] = {0};
void IpsApplyPatches(UINT8*, char*, UINT32, bool) {}

// the date and time recordings replay (burn.cpp reads it only while one plays)
struct MovieExtInfo
{
	UINT32 year, month;
	UINT16 day, dayofweek;
	UINT32 hour, minute, second;
};
struct MovieExtInfo MovieInfo = {0, 0, 0, 0, 0, 0, 0};

INT32 is_netgame_or_recording()
{
	return 0;
}

// a driver changed its resolution (or aspect): fe_burn.cpp sizes its picture buffer again at once (it also checks
// before every frame)
void FeBurnReinitialiseVideo();
void Reinitialise()
{
	FeBurnReinitialiseVideo();
}
void ReinitialiseVideo()
{
	FeBurnReinitialiseVideo();
}

// TCHAR is char here: the text as it is (into pszOutString when given)
char* TCHARToANSI(const TCHAR* pszInString, char* pszOutString, INT32 nOutSize)
{
	if (pszOutString)
	{
		strncpy(pszOutString, pszInString, nOutSize > 0 ? nOutSize : 0);
		if (nOutSize > 0)
			pszOutString[nOutSize - 1] = 0;
		return pszOutString;
	}
	return (char*)pszInString;
}

// (2.7, fbneo-ps5#11) what FBNeo's cheat loader (src/burner/conc.cpp) takes from its frontends' misc.cpp, written again
// here (weak: the host tool that writes the DAT links FBNeo's misc.cpp, whose own ones then count).
// LabelCheck: past the whitespace, does s start with the label? Then where it ends, else NULL.
__attribute__((weak)) TCHAR* LabelCheck(TCHAR* s, TCHAR* pszLabel)
{
	if (!s || !pszLabel)
		return NULL;
	while (isspace((unsigned char)*s))
		s++;
	const size_t n = strlen(pszLabel);
	return strncmp(s, pszLabel, n) == 0 ? s + n : NULL;
}

// QuoteRead: the next word past the whitespace, or the text between double quotes (cut at 255 characters), into a
// buffer that keeps it until the next call (*ppszQuote); *ppszEnd: where reading stopped (past the closing quote)
__attribute__((weak)) INT32 QuoteRead(TCHAR** ppszQuote, TCHAR** ppszEnd, TCHAR* pszSrc)
{
	static TCHAR szQuote[256];
	TCHAR* s = pszSrc;
	while (isspace((unsigned char)*s))
		s++;
	TCHAR* e = s;
	if (*s == '"')
	{
		e = ++s;
		while (*e && *e != '"')
			e++;
	}
	else
		while (*e && !isspace((unsigned char)*e))
			e++;
	const size_t n = size_t(e - s) < sizeof(szQuote) - 1 ? size_t(e - s) : sizeof(szQuote) - 1;
	memcpy(szQuote, s, n);
	szQuote[n] = 0;
	if (*e == '"')
		e++;
	if (ppszQuote)
		*ppszQuote = szQuote;
	if (ppszEnd)
		*ppszEnd = e;
	return 0;
}

// the files are read as they are (FBNeo's Windows frontend looks for a UTF-16 one first): conc.cpp opens them "rt"
TCHAR* AdaptiveEncodingReads(const TCHAR*)
{
	return NULL;
}

// a CD game's name: no CD systems here (conc.cpp asks only for one)
TCHAR* CDInfo_GamePrefix()
{
	return NULL;
}

// Neo Geo CD: not in this port (its drivers are not listed); the CD interface answers "no disc"
CDEmuStatusValue CDEmuStatus = idle;
TCHAR CDEmuImage[MAX_PATH] = "";
INT32 CDEmuStop() { return 1; }
INT32 CDEmuPlay(UINT8, UINT8, UINT8) { return 1; }
INT32 CDEmuLoadSector(INT32, char*) { return 0; }
UINT8* CDEmuReadTOC(INT32) { return NULL; }
UINT8* CDEmuReadQChannel() { return NULL; }
INT32 CDEmuGetSoundBuffer(INT16*, INT32) { return 1; }
INT32 CDEmuScan(INT32, INT32*) { return 0; }
TCHAR* GetIsoPath() { return NULL; }
// (2.7, upstream since) the Mega Drive core's MegaSD and Sega CD parts (megasd.h, segacd.cpp; only the home console's
// drivers, not listed here, start them): no disc either
INT32 CDEmuInit() { return 1; }
INT32 CDEmuExit() { return 0; }
INT32 CDEmuReadDataSector(INT32, UINT8*) { return 0; }
INT32 CDEmuSetVolume(double) { return 0; }
INT32 CDEmuGetCurrentLBA() { return 0; }
void CDEmuSetTraySupported(INT32) {}
INT32 CDEmuIsTrayOpen() { return 0; }
UINT32 CDEmuGetDiscChanges() { return 0; }
INT32 NeoCDInfo_Init() { return 0; }
TCHAR* NeoCDInfo_Text(INT32) { return NULL; }
INT32 NeoCDInfo_ID() { return 0; }
void NeoCDInfo_SetTitle() {}
void NeoCDInfo_Exit() {}
