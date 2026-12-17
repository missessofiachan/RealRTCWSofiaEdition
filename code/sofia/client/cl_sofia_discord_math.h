#ifndef CL_SOFIA_DISCORD_MATH_H
#define CL_SOFIA_DISCORD_MATH_H

#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define SOFIA_DISCORD_MAX_FIELD_BYTES 128

typedef struct {
	const char *map;
	const char *name;
} sofiaMapName_t;

typedef struct {
	const char *raw;
	const char *name;
} sofiaWeaponName_t;

typedef struct {
	char map[64];
	char weap[64];
	int hp;
	int sF;
	int sT;
	int tF;
	int tT;
	int isSurv;
	int wave;
	int kills;
	int score;
} sofiaRpcState_t;

typedef struct {
	char rawState[256];
	int isMod;
	char modName[96];
	int difficulty;
	int hasDifficulty;
} sofiaRpcSnapshot_t;

typedef struct {
	char details[256];
	char state[256];
	char largeImage[64];
	char largeText[256];
	char smallImage[64];
	char smallText[256];
	char contextKey[192];
} sofiaRpcCard_t;

static const sofiaMapName_t g_sofiaMapNames[] = {
	/* Base Game (Return to Castle Wolfenstein) */
	{ "escape1", "Ominous Rumors: Escape!" },
	{ "escape2", "Ominous Rumors: Castle Keep" },
	{ "tram", "Ominous Rumors: Tram Ride" },
	{ "village1", "Dark Secret: Village" },
	{ "crypt1", "Dark Secret: Catacombs" },
	{ "crypt2", "Dark Secret: Crypt" },
	{ "church", "Dark Secret: The Defiled Church" },
	{ "boss1", "Dark Secret: The Dark Secret" },
	{ "forest", "Weapons of Vengeance: Forest Compound" },
	{ "rocket", "Weapons of Vengeance: Rocket Base" },
	{ "baseout", "Weapons of Vengeance: Radar Installation" },
	{ "assault", "Weapons of Vengeance: Air Base Assault" },
	{ "sfm", "Deadly Designs: Kugelstadt" },
	{ "factory", "Deadly Designs: The Bombed Factory" },
	{ "trainyard", "Deadly Designs: The Trainyards" },
	{ "swf", "Deadly Designs: Secret Weapons Facility" },
	{ "norway", "Deathshead's Playground: Ice Station Norway" },
	{ "xlabs", "Deathshead's Playground: X-Labs" },
	{ "boss2", "Deathshead's Playground: Super Soldier" },
	{ "dam", "Return Engagement: Bramburg Dam" },
	{ "village2", "Return Engagement: Paderborn Village" },
	{ "chateau", "Return Engagement: Chateau Schufstaffel" },
	{ "dark", "Return Engagement: Unhallowed Ground" },
	{ "dig", "Operation Resurrection: The Dig" },
	{ "castle", "Operation Resurrection: Return to Castle Wolfenstein" },
	{ "end", "Operation Resurrection: Heinrich" },

	/* RealRTCW Interactive Hub (Malta OSA Headquarters) */
	{ "malta_1", "Malta HQ: 1st Visit" },
	{ "malta_2", "Malta HQ: 2nd Visit" },
	{ "malta_3", "Malta HQ: 3rd Visit" },
	{ "malta_4", "Malta HQ: 4th Visit" },
	{ "malta_5", "Malta HQ: Epilogue" },

	/* Cursed Sands DLC (Restored PS2 / Xbox Egypt Prologue) */
	{ "intro", "Cursed Sands: Ras el-Hadid (Intro)" },
	{ "ee1", "Cursed Sands: Ras el-Hadid" },
	{ "ee2", "Cursed Sands: Inner City" },
	{ "ee3", "Cursed Sands: Headquarters" },
	{ "ee4", "Cursed Sands: Ruins" },
	{ "ee5", "Cursed Sands: Ritual Chamber" },
	{ "ee6", "Cursed Sands: Tombs" },
	{ "ee7", "Cursed Sands: Lower Tombs" },

	/* Workshop / Standalone Campaigns */
	{ "karsiah", "Karsiah Raid" },

	/* The Dark Army: Uprising */
	{ "dayprologue", "The Dark Army (Day): Prologue" },
	{ "daystart", "The Dark Army (Day): Cutscene 1" },
	{ "dayvillage", "The Dark Army (Day): Village" },
	{ "daysewers", "The Dark Army (Day): Sewers" },
	{ "daycrypt", "The Dark Army (Day): Crypt" },
	{ "daytrack_cut", "The Dark Army (Day): Cutscene 2" },
	{ "daytrack", "The Dark Army (Day): Track" },
	{ "daybase", "The Dark Army (Day): Base" },
	{ "dayepilogue", "The Dark Army (Day): Epilogue" },
	{ "nightprologue", "The Dark Army (Night): Prologue" },
	{ "nightstart", "The Dark Army (Night): Cutscene 1" },
	{ "nightvillage", "The Dark Army (Night): Village" },
	{ "nightsewers", "The Dark Army (Night): Sewers" },
	{ "nightcrypt", "The Dark Army (Night): Crypt" },
	{ "nighttrack_cut", "The Dark Army (Night): Cutscene 2" },
	{ "nighttrack", "The Dark Army (Night): Track" },
	{ "nightbase", "The Dark Army (Night): Base" },
	{ "nightepilogue", "The Dark Army (Night): Epilogue" },
	{ "darkprologue", "The Dark Army (Dark): Prologue" },
	{ "darkstart", "The Dark Army (Dark): Cutscene 1" },
	{ "darkvillage", "The Dark Army (Dark): Village" },
	{ "darksewers", "The Dark Army (Dark): Sewers" },
	{ "darkcrypt", "The Dark Army (Dark): Crypt" },
	{ "darktrack_cut", "The Dark Army (Dark): Cutscene 2" },
	{ "darktrack", "The Dark Army (Dark): Track" },
	{ "darkbase", "The Dark Army (Dark): Base" },
	{ "darkepilogue", "The Dark Army (Dark): Epilogue" },
	{ "realm1", "The Dark Army: Dark Realm 1" },
	{ "realm2", "The Dark Army: Dark Realm 2" },
	{ "realm3", "The Dark Army: Dark Realm 3" },

	/* Enemy Territory Single-Player */
	{ "oasis", "Siwa Oasis" },
	{ "oasis2", "Siwa Oasis - Part 2" },
	{ "oasis3", "Siwa Oasis - Part 3" },
	{ "battery", "Seawall Battery" },
	{ "battery2", "Seawall Battery - Part 2" },
	{ "battery3", "Seawall Battery - Part 3" },
	{ "goldrush", "Gold Rush" },
	{ "radar", "Wurzburg Radar" },
	{ "radar2", "Wurzburg Radar - Part 2" },
	{ "radar3", "Wurzburg Radar - Part 3" },
	{ "winter_radar", "Winter Wurzburg Radar" },
	{ "winter_radar2", "Winter Wurzburg Radar - Part 2" },
	{ "winter_radar3", "Winter Wurzburg Radar - Part 3" },
	{ "railgun", "Railgun" },
	{ "railgun2", "Railgun - Part 2" },
	{ "fueldump", "Fuel Dump" },
	{ "fueldump2", "Fuel Dump - Part 2" },
	{ "fueldump3", "Fuel Dump - Part 3" },
	{ "fueldump4", "Fuel Dump - Part 4" },
	{ "ice", "Ice" },
	{ "warbell", "Warbell" },
	{ "warbell2", "Warbell - Part 2" },

	/* Survival Mode */
	{ "sv_barn", "Survival: Barn" },
	{ "sv_boss1", "Survival: Defiled Church" },
	{ "sv_castle", "Survival: Castle Wolfenstein" },
	{ "sv_crypt1", "Survival: Crypt" },
	{ "sv_dig", "Survival: Dig" },
	{ "sv_escape2", "Survival: Castle Keep" },
	{ "sv_karsiah", "Survival: Karsiah" },
	{ "sv_kugelstadt", "Survival: Kugelstadt" },
	{ "sv_norway", "Survival: Norway" },
	{ "sv_river_outpost", "Survival: River Outpost" },
	{ "sv_safe", "Survival: Safe" },
	{ "sv_ee1", "Survival: Ras el-Hadid" },
	{ "sv_ee2", "Survival: Inner City" },
	{ "sv_ee3", "Survival: Headquarters" },
	{ "sv_ee4", "Survival: Ruins" },
	{ "sv_ee5", "Survival: Ritual Chamber" },
	{ "sv_ee6", "Survival: Tombs" },
	{ "sv_ee7", "Survival: Lower Tombs" },

	{ NULL, NULL } };

static const sofiaWeaponName_t g_sofiaWeaponNames[] = {
	/* Melee */
	{ "Knife", "Combat Knife" },
	{ "Boot", "Boot Kick" },

	/* Pistols & Revolvers */
	{ "Luger", "Luger P08" },
	{ "sp5 pistol", "Luger P08 (Suppressed)" },
	{ "Silencer", "Luger P08 (Suppressed)" },
	{ "Colt", "Colt M1911A1" },
	{ "Dual Colts", "Dual Colt M1911A1" },
	{ "tt33", "Tokarev TT-33" },
	{ "Dual TT33", "Dual Tokarev TT-33" },
	{ "hdm", "High Standard HDM" },
	{ "revolver", "Smith & Wesson M1917" },

	/* Submachine Guns */
	{ "MP34", "Steyr-Solothurn MP 34" },
	{ "MP40", "Maschinenpistole 40 (MP 40)" },
	{ "Thompson", "M1A1 Thompson" },
	{ "Sten", "Sten Mk II (Suppressed)" },
	{ "ppsh", "PPSh-41" },

	/* Rifles & Carbines */
	{ "Mauser Rifle", "Karabiner 98k (Kar98k)" },
	{ "Sniper Scope", "Karabiner 98k (Scoped)" },
	{ "mosin", "Mosin-Nagant M91/30" },
	{ "m1garand", "M1 Garand" },
	{ "m7", "M1 Garand (M7 Grenade Launcher)" },
	{ "g43", "Gewehr 43" },
	{ "m1941", "M1941 Johnson Rifle" },
	{ "m1941scope", "M1941 Johnson Rifle (Scoped)" },
	{ "delisle", "De Lisle Commando Carbine" },
	{ "delislescope", "De Lisle Commando Carbine (Scoped)" },
	{ "garand", "OSA M1S Snooper Rifle" },
	{ "Snooper Rifle", "OSA M1S Snooper Rifle (Scoped)" },

	/* Assault & Automatic Rifles */
	{ "FG42 Paratroop Rifle", "Fallschirmjägergewehr 42 (FG 42)" },
	{ "FG42 Scope", "Fallschirmjägergewehr 42 (Scoped)" },
	{ "MP44", "Sturmgewehr 44 (StG 44)" },
	{ "BAR", "Browning Automatic Rifle (M1918A2)" },

	/* Shotguns */
	{ "m97", "Winchester Model 1897 Trench Gun" },
	{ "auto5", "Browning Auto-5" },
	{ "m30", "M30 Luftwaffe Drilling" },

	/* Machine Guns & Heavy / Secret Weapons */
	{ "browning", "Browning M1919A6" },
	{ "mg42m", "Maschinengewehr 42 (MG 42)" },
	{ "Panzerfaust", "Panzerfaust 60" },
	{ "Flamethrower", "Flammenwerfer 41" },
	{ "Venom", "Venom Gun" },
	{ "Tesla Gun", "Tesla Gun" },
	{ "Holy Cross", "Holy Cross" },

	/* Explosives & Equipment */
	{ "Grenade", "Stielhandgranate 24" },
	{ "Pineapple", "Mk 2 Pineapple Grenade" },
	{ "Dynamite Weapon", "Dynamite" },
	{ "poison gas", "Poison Gas Grenade" },
	{ "smokeGrenade", "Airstrike Smoke Marker" },
	{ "smokebomb", "Smoke Bomb" },
	{ "Artillery", "Artillery Spotter" },

	{ NULL, NULL }
};

static inline void SofiaDiscord_Utf8Truncate( char *s, size_t maxBytes ) {
	size_t len;
	size_t i;
	size_t leadIdx;
	unsigned char lead;
	size_t expectedLen;

	if ( !s ) {
		return;
	}
	len = strlen( s );
	if ( len == 0 ) {
		return;
	}

	i = ( len > maxBytes ) ? maxBytes : len;
	/* Rewind past any UTF-8 continuation bytes (10xxxxxx) */
	while ( i > 0 && ( (unsigned char)s[i] & 0xC0u ) == 0x80u ) {
		i--;
	}
	if ( i == 0 ) {
		s[0] = '\0';
		return;
	}

	/* Check if the byte at i-1 is a multi-byte leading byte whose sequence was cut */
	leadIdx = i - 1;
	while ( leadIdx > 0 && ( (unsigned char)s[leadIdx] & 0xC0u ) == 0x80u ) {
		leadIdx--;
	}
	lead = (unsigned char)s[leadIdx];
	if ( lead < 0x80u ) {
		expectedLen = 1;
	} else if ( ( lead & 0xE0u ) == 0xC0u ) {
		expectedLen = 2;
	} else if ( ( lead & 0xF0u ) == 0xE0u ) {
		expectedLen = 3;
	} else if ( ( lead & 0xF8u ) == 0xF0u ) {
		expectedLen = 4;
	} else {
		/* Invalid leading byte */
		s[leadIdx] = '\0';
		return;
	}

	if ( leadIdx + expectedLen > i ) {
		i = leadIdx;
	}
	s[i] = '\0';
}

static inline void SofiaDiscord_StrlcpyUtf8( char *dst, const char *src, size_t dstsz ) {
	if ( !dst || dstsz == 0 ) {
		return;
	}
	if ( !src ) {
		dst[0] = '\0';
		return;
	}
	snprintf( dst, dstsz, "%s", src );
	SofiaDiscord_Utf8Truncate( dst, dstsz - 1 );
}

static inline void SofiaDiscord_FormatTitleCase( const char *in, char *out, size_t outsz, size_t start ) {
	size_t j = start;
	int cap = 1;
	if ( !out || outsz == 0 ) {
		return;
	}
	while ( in && *in && j + 1 < outsz ) {
		if ( *in == '_' || *in == '-' ) {
			out[j++] = ' ';
			cap = 1;
		} else {
			out[j++] = cap ? (char)toupper( (unsigned char)*in ) : *in;
			cap = 0;
		}
		in++;
	}
	out[j] = '\0';
	SofiaDiscord_Utf8Truncate( out, outsz - 1 );
}

static inline void SofiaDiscord_FormatMapName( const char *raw, char *out, size_t outsz ) {
	size_t i;
	if ( !out || outsz == 0 ) {
		return;
	}
	if ( !raw || !raw[0] ) {
		SofiaDiscord_StrlcpyUtf8( out, "Unknown Map", outsz );
		return;
	}

	for ( i = 0; g_sofiaMapNames[i].map != NULL; i++ ) {
		if ( strcasecmp( raw, g_sofiaMapNames[i].map ) == 0 ) {
			SofiaDiscord_StrlcpyUtf8( out, g_sofiaMapNames[i].name, outsz );
			return;
		}
	}

	/* The Dark Army: *_start, *_prologue, *_village, *_sewers, *_crypt, *_base, *_track, *_epilogue, realm1..10 */
	if ( strncasecmp( raw, "realm", 5 ) == 0 && isdigit( (unsigned char)raw[5] ) ) {
		snprintf( out, outsz, "The Dark Army: Realm %s", raw + 5 );
		SofiaDiscord_Utf8Truncate( out, outsz - 1 );
		return;
	}
	if ( strstr( raw, "day_" ) || strstr( raw, "night_" ) || strstr( raw, "dark_" ) ) {
		SofiaDiscord_StrlcpyUtf8( out, "The Dark Army: ", outsz );
		SofiaDiscord_FormatTitleCase( raw, out, outsz, strlen( out ) );
		return;
	}

	SofiaDiscord_FormatTitleCase( raw, out, outsz, 0 );
}

static inline void SofiaDiscord_FormatWeaponName( const char *raw, char *out, size_t outsz ) {
	size_t i;
	if ( !out || outsz == 0 ) {
		return;
	}
	if ( !raw || !raw[0] ) {
		SofiaDiscord_StrlcpyUtf8( out, "None", outsz );
		return;
	}

	for ( i = 0; g_sofiaWeaponNames[i].raw != NULL; i++ ) {
		if ( strcasecmp( raw, g_sofiaWeaponNames[i].raw ) == 0 ) {
			SofiaDiscord_StrlcpyUtf8( out, g_sofiaWeaponNames[i].name, outsz );
			return;
		}
	}

	/* Fallback: pass through unknown / mod-added weapon names as-is */
	SofiaDiscord_StrlcpyUtf8( out, raw, outsz );
}

static inline int SofiaDiscord_NextPipeField( const char **cursor, char *out, size_t outsz ) {
	const char *p;
	const char *sep;
	size_t len;

	if ( !cursor || !*cursor ) {
		return 0;
	}
	p = *cursor;
	sep = strchr( p, '|' );
	if ( sep ) {
		len = (size_t)( sep - p );
		*cursor = sep + 1;
	} else {
		len = strlen( p );
		*cursor = NULL;
	}

	if ( out && outsz > 0 ) {
		if ( len >= outsz ) {
			len = outsz - 1;
		}
		if ( len > 0 ) {
			memcpy( out, p, len );
		}
		out[len] = '\0';
	}
	return 1;
}

static inline int SofiaDiscord_ParseIntField( const char **cursor, int fallback ) {
	char tmp[32];
	char *end = NULL;
	long v;
	if ( !SofiaDiscord_NextPipeField( cursor, tmp, sizeof( tmp ) ) || tmp[0] == '\0' ) {
		return fallback;
	}
	v = strtol( tmp, &end, 10 );
	if ( end == tmp ) {
		return fallback;
	}
	return (int)v;
}

static inline int SofiaDiscord_ParseRpcState( const char *raw, sofiaRpcState_t *st ) {
	const char *cursor = raw;
	if ( !raw || !raw[0] || !st ) {
		return 0;
	}
	memset( st, 0, sizeof( *st ) );
	st->hp = 100;
	SofiaDiscord_StrlcpyUtf8( st->weap, "None", sizeof( st->weap ) );

	if ( !SofiaDiscord_NextPipeField( &cursor, st->map, sizeof( st->map ) ) || st->map[0] == '\0' ) {
		return 0;
	}
	if ( !cursor ) {
		return 0;
	}

	st->hp = SofiaDiscord_ParseIntField( &cursor, 100 );
	if ( SofiaDiscord_NextPipeField( &cursor, st->weap, sizeof( st->weap ) ) ) {
		if ( st->weap[0] == '\0' ) {
			SofiaDiscord_StrlcpyUtf8( st->weap, "None", sizeof( st->weap ) );
		}
	}
	st->sF = SofiaDiscord_ParseIntField( &cursor, 0 );
	st->sT = SofiaDiscord_ParseIntField( &cursor, 0 );
	st->tF = SofiaDiscord_ParseIntField( &cursor, 0 );
	st->tT = SofiaDiscord_ParseIntField( &cursor, 0 );
	st->isSurv = SofiaDiscord_ParseIntField( &cursor, 0 );
	st->wave = SofiaDiscord_ParseIntField( &cursor, 0 );
	st->kills = SofiaDiscord_ParseIntField( &cursor, 0 );
	st->score = SofiaDiscord_ParseIntField( &cursor, 0 );
	return 1;
}

static inline void SofiaDiscord_CleanModDescription( const char *raw, char *out, size_t outsz ) {
	const char *p = raw;
	size_t j = 0;

	if ( !out || outsz == 0 ) {
		return;
	}
	out[0] = '\0';
	if ( !raw ) {
		return;
	}

	/* Find first non-empty line */
	while ( *p ) {
		while ( *p == '\r' || *p == '\n' || *p == ' ' || *p == '\t' ) {
			p++;
		}
		if ( *p ) {
			break;
		}
	}

	while ( *p && *p != '\r' && *p != '\n' && j + 1 < outsz ) {
		unsigned char c = (unsigned char)*p++;
		if ( c == '^' && *p && *p != '\r' && *p != '\n' ) {
			if ( *p == '^' ) {
				p++;
			} else {
				p++;
				continue;
			}
		}
		if ( c < 0x20 ) {
			c = ' ';
		}
		out[j++] = (char)c;
	}
	out[j] = '\0';

	/* Trim trailing spaces */
	while ( j > 0 && ( out[j - 1] == ' ' || out[j - 1] == '\t' ) ) {
		out[--j] = '\0';
	}
	SofiaDiscord_Utf8Truncate( out, outsz - 1 );
}

static inline void SofiaDiscord_JsonEscape( const char *in, char *out, size_t outsz ) {
	size_t j = 0;
	if ( !out || outsz == 0 ) {
		return;
	}
	while ( in && *in ) {
		unsigned char c = (unsigned char)*in++;
		/* Strip RTCW / Quake ^color sequences (preserve ^^ as literal ^) */
		if ( c == '^' && *in ) {
			if ( *in == '^' ) {
				in++;
			} else {
				in++;
				continue;
			}
		}
		if ( c < 0x20 ) {
			c = ' ';
		}
		if ( c == '"' || c == '\\' ) {
			if ( j + 2 >= outsz ) {
				break;
			}
			out[j++] = '\\';
			out[j++] = (char)c;
		} else {
			if ( j + 1 >= outsz ) {
				break;
			}
			out[j++] = (char)c;
		}
	}
	out[j] = '\0';
	SofiaDiscord_Utf8Truncate( out, outsz - 1 );
	/* Never leave a dangling backslash if UTF-8 rewind happened right after '\' */
	j = strlen( out );
	if ( j > 0 && out[j - 1] == '\\' ) {
		size_t bs = 0;
		size_t k = j;
		while ( k > 0 && out[k - 1] == '\\' ) {
			bs++;
			k--;
		}
		if ( ( bs % 2u ) == 1u ) {
			out[j - 1] = '\0';
		}
	}
}

static inline const char *SofiaDiscord_DifficultyName( int skill ) {
	switch ( skill ) {
	case 0:
		return "Can I Play, Daddy?";
	case 1:
		return "Don't Hurt Me!";
	case 2:
		return "Bring 'em On!";
	case 3:
		return "I Am Death Incarnate!";
	case 4:
		return "Realism";
	case 5:
		return "Survival";
	default:
		return "Bring 'em On!";
	}
}

static inline const char *SofiaDiscord_DifficultyEmoji( int skill ) {
	switch ( skill ) {
	case 0:
		return "\xF0\x9F\x9B\xA1\xEF\xB8\x8F"; /* 🛡️ */
	case 1:
		return "\xF0\x9F\x8E\x96\xEF\xB8\x8F"; /* 🎖️ */
	case 2:
		return "\xE2\x9A\x94\xEF\xB8\x8F"; /* ⚔️ */
	case 3:
		return "\xF0\x9F\x92\x80"; /* 💀 */
	case 4:
		return "\xF0\x9F\x94\xA5"; /* 🔥 */
	case 5:
		return "\xE2\x98\xA0\xEF\xB8\x8F"; /* ☠️ */
	default:
		return "\xE2\x9A\x94\xEF\xB8\x8F"; /* ⚔️ */
	}
}

static inline const char *SofiaDiscord_DifficultyAssetKey( int skill ) {
	switch ( skill ) {
	case 0:
		return "diff_0";
	case 1:
		return "diff_1";
	case 2:
		return "diff_2";
	case 3:
		return "diff_3";
	case 4:
		return "diff_4";
	case 5:
		return "diff_5";
	default:
		return "diff_2";
	}
}

static inline const char *SofiaDiscord_HpEmoji( int hp ) {
	if ( hp <= 0 ) {
		return "\xF0\x9F\xAA\xA6"; /* 🪦 */
	}
	if ( hp <= 34 ) {
		return "\xF0\x9F\xA9\xB8"; /* 🩸 */
	}
	if ( hp <= 69 ) {
		return "\xF0\x9F\x92\x9B"; /* 💛 */
	}
	return "\xE2\x9D\xA4\xEF\xB8\x8F"; /* ❤️ */
}

static inline int SofiaDiscord_StrContainsI( const char *haystack, const char *needle ) {
	size_t nlen;
	if ( !haystack || !needle || !needle[0] ) {
		return 0;
	}
	nlen = strlen( needle );
	while ( *haystack ) {
		if ( strncasecmp( haystack, needle, nlen ) == 0 ) {
			return 1;
		}
		haystack++;
	}
	return 0;
}

static inline const char *SofiaDiscord_WeaponEmoji( const char *weap ) {
	if ( !weap || !weap[0] ) {
		return "\xF0\x9F\x94\xAB"; /* 🔫 */
	}
	if ( SofiaDiscord_StrContainsI( weap, "knife" ) ||
		 SofiaDiscord_StrContainsI( weap, "melee" ) ||
		 SofiaDiscord_StrContainsI( weap, "boot" ) ||
		 SofiaDiscord_StrContainsI( weap, "kick" ) ) {
		return "\xF0\x9F\x94\xAA"; /* 🔪 */
	}
	if ( SofiaDiscord_StrContainsI( weap, "grenade" ) ||
		 SofiaDiscord_StrContainsI( weap, "dynamite" ) ||
		 SofiaDiscord_StrContainsI( weap, "panzer" ) ||
		 SofiaDiscord_StrContainsI( weap, "rocket" ) ||
		 SofiaDiscord_StrContainsI( weap, "mortar" ) ||
		 SofiaDiscord_StrContainsI( weap, "bazooka" ) ||
		 SofiaDiscord_StrContainsI( weap, "m7" ) ) {
		return "\xF0\x9F\x92\xA3"; /* 💣 */
	}
	if ( SofiaDiscord_StrContainsI( weap, "flame" ) ) {
		return "\xF0\x9F\x94\xA5"; /* 🔥 */
	}
	if ( SofiaDiscord_StrContainsI( weap, "tesla" ) ||
		 SofiaDiscord_StrContainsI( weap, "venom" ) ) {
		return "\xE2\x9A\xA1"; /* ⚡ */
	}
	if ( SofiaDiscord_StrContainsI( weap, "sniper" ) ||
		 SofiaDiscord_StrContainsI( weap, "mauser" ) ||
		 SofiaDiscord_StrContainsI( weap, "scoped" ) ||
		 SofiaDiscord_StrContainsI( weap, "garand" ) ||
		 SofiaDiscord_StrContainsI( weap, "fg42" ) ||
		 SofiaDiscord_StrContainsI( weap, "delisle" ) ) {
		return "\xF0\x9F\x8E\xAF"; /* 🎯 */
	}
	return "\xF0\x9F\x94\xAB"; /* 🔫 */
}

static inline void SofiaDiscord_ClampDiscordField( char *s, const char *fallback ) {
	SofiaDiscord_Utf8Truncate( s, SOFIA_DISCORD_MAX_FIELD_BYTES );
	if ( strlen( s ) < 2 ) {
		snprintf( s, SOFIA_DISCORD_MAX_FIELD_BYTES + 1, "%s", fallback );
	}
}

static inline void SofiaDiscord_BuildCard( const sofiaRpcSnapshot_t *snap, sofiaRpcCard_t *card ) {
	const char *diffName;
	const char *diffEmoji;
	const char *diffKey;
	sofiaRpcState_t st;
	int inGame = 0;

	if ( !snap || !card ) {
		return;
	}
	memset( card, 0, sizeof( *card ) );

	diffName = SofiaDiscord_DifficultyName( snap->difficulty );
	diffEmoji = SofiaDiscord_DifficultyEmoji( snap->difficulty );
	diffKey = SofiaDiscord_DifficultyAssetKey( snap->difficulty );

	if ( snap->isMod && snap->modName[0] ) {
		snprintf( card->largeText, sizeof( card->largeText ),
				  "\xF0\x9F\x93\xA6 %s \xE2\x80\xA2 RealRTCW Sofia Edition", snap->modName );
	} else {
		snprintf( card->largeText, sizeof( card->largeText ),
				  "\xF0\x9F\x90\xBA RealRTCW \xE2\x80\x94 Sofia Edition" );
	}

	if ( strcmp( snap->rawState, "MENU" ) != 0 && SofiaDiscord_ParseRpcState( snap->rawState, &st ) ) {
		inGame = 1;
	}

	if ( !inGame ) {
		if ( snap->isMod && snap->modName[0] ) {
			snprintf( card->details, sizeof( card->details ),
					  "\xF0\x9F\x93\xA6 %s \xE2\x80\xA2 Main Menu", snap->modName );
		} else {
			snprintf( card->details, sizeof( card->details ),
					  "\xF0\x9F\x8F\xB0 Main Menu" );
		}

		if ( snap->hasDifficulty ) {
			snprintf( card->state, sizeof( card->state ),
					  "\xF0\x9F\x8E\xAF Ready for Action \xE2\x80\xA2 %s %s", diffEmoji, diffName );
		} else {
			snprintf( card->state, sizeof( card->state ),
					  "\xE2\x9A\x99\xEF\xB8\x8F Sofia Edition" );
		}

		SofiaDiscord_StrlcpyUtf8( card->largeImage, "menu", sizeof( card->largeImage ) );
		SofiaDiscord_StrlcpyUtf8( card->smallImage, diffKey, sizeof( card->smallImage ) );
		snprintf( card->smallText, sizeof( card->smallText ),
				  "%s Difficulty: %s", diffEmoji, diffName );
		snprintf( card->contextKey, sizeof( card->contextKey ),
				  "MENU:%d:%s:%d", snap->isMod ? 1 : 0, snap->modName, snap->difficulty );
	} else {
		char prettyMap[96];
		char prettyWeap[64];
		const char *hpEmoji = SofiaDiscord_HpEmoji( st.hp );
		const char *weapEmoji = SofiaDiscord_WeaponEmoji( st.weap );

		SofiaDiscord_FormatMapName( st.map, prettyMap, sizeof( prettyMap ) );
		SofiaDiscord_FormatWeaponName( st.weap, prettyWeap, sizeof( prettyWeap ) );
		snprintf( card->contextKey, sizeof( card->contextKey ),
				  "%d:%s:%d:%s:%d", st.isSurv ? 1 : 0, st.map, snap->isMod ? 1 : 0, snap->modName, snap->difficulty );

		if ( st.isSurv ) {
			if ( snap->hasDifficulty ) {
				snprintf( card->details, sizeof( card->details ),
						  "\xF0\x9F\x8C\x8A Wave %d \xE2\x80\xA2 %s \xE2\x80\xA2 %s %s",
						  st.wave, prettyMap, diffEmoji, diffName );
			} else {
				snprintf( card->details, sizeof( card->details ),
						  "\xF0\x9F\x8C\x8A Wave %d \xE2\x80\xA2 %s", st.wave, prettyMap );
			}
			snprintf( card->state, sizeof( card->state ),
					  "%s %d%% \xE2\x80\xA2 %s %s \xE2\x80\xA2 \xE2\x98\xA0\xEF\xB8\x8F %d \xE2\x80\xA2 \xE2\xAD\x90 %d",
					  hpEmoji, st.hp, weapEmoji, prettyWeap, st.kills, st.score );
			SofiaDiscord_StrlcpyUtf8( card->largeImage, "survival", sizeof( card->largeImage ) );
			SofiaDiscord_StrlcpyUtf8( card->smallImage, "mode_survival", sizeof( card->smallImage ) );
			snprintf( card->smallText, sizeof( card->smallText ),
					  "\xF0\x9F\x8C\x8A Survival Mode \xE2\x80\xA2 %s %s", diffEmoji, diffName );
		} else {
			if ( snap->isMod && snap->modName[0] ) {
				if ( snap->hasDifficulty ) {
					snprintf( card->details, sizeof( card->details ),
							  "\xF0\x9F\x97\xBA\xEF\xB8\x8F %s \xE2\x80\xA2 \xF0\x9F\x93\xA6 %s \xE2\x80\xA2 %s %s",
							  prettyMap, snap->modName, diffEmoji, diffName );
				} else {
					snprintf( card->details, sizeof( card->details ),
							  "\xF0\x9F\x97\xBA\xEF\xB8\x8F %s \xE2\x80\xA2 \xF0\x9F\x93\xA6 %s",
							  prettyMap, snap->modName );
				}
			} else {
				if ( snap->hasDifficulty ) {
					snprintf( card->details, sizeof( card->details ),
							  "\xF0\x9F\x97\xBA\xEF\xB8\x8F %s \xE2\x80\xA2 %s %s",
							  prettyMap, diffEmoji, diffName );
				} else {
					snprintf( card->details, sizeof( card->details ),
							  "\xF0\x9F\x97\xBA\xEF\xB8\x8F %s", prettyMap );
				}
			}

			snprintf( card->state, sizeof( card->state ),
					  "%s %d%% \xE2\x80\xA2 %s %s \xE2\x80\xA2 \xE2\x98\xA0\xEF\xB8\x8F %d",
					  hpEmoji, st.hp, weapEmoji, prettyWeap, st.kills );

			if ( st.sT > 0 ) {
				size_t curLen = strlen( card->state );
				snprintf( card->state + curLen, sizeof( card->state ) - curLen,
						  " \xE2\x80\xA2 \xF0\x9F\x94\x8D %d/%d", st.sF, st.sT );
			}
			if ( st.tT > 0 ) {
				size_t curLen = strlen( card->state );
				snprintf( card->state + curLen, sizeof( card->state ) - curLen,
						  " \xE2\x80\xA2 \xF0\x9F\x8F\x86 %d/%d", st.tF, st.tT );
			}

			SofiaDiscord_StrlcpyUtf8( card->largeImage, "campaign", sizeof( card->largeImage ) );
			SofiaDiscord_StrlcpyUtf8( card->smallImage, diffKey, sizeof( card->smallImage ) );
			snprintf( card->smallText, sizeof( card->smallText ),
					  "%s Difficulty: %s", diffEmoji, diffName );
		}
	}

	SofiaDiscord_ClampDiscordField( card->details, "RealRTCW" );
	SofiaDiscord_ClampDiscordField( card->state, "Playing" );
	SofiaDiscord_ClampDiscordField( card->largeText, "RealRTCW" );
	SofiaDiscord_ClampDiscordField( card->smallText, "RealRTCW" );
}

static inline int SofiaDiscord_BuildSetActivityJson(
	const sofiaRpcCard_t *card,
	int pid,
	long startTime,
	unsigned long nonce,
	char *payload,
	size_t payloadSz ) {
	char dEsc[512], sEsc[512], ltEsc[512], stEsc[512];
	int n;

	if ( !card || !payload || payloadSz == 0 ) {
		return 0;
	}

	SofiaDiscord_JsonEscape( card->details, dEsc, sizeof( dEsc ) );
	SofiaDiscord_JsonEscape( card->state, sEsc, sizeof( sEsc ) );
	SofiaDiscord_JsonEscape( card->largeText, ltEsc, sizeof( ltEsc ) );
	SofiaDiscord_JsonEscape( card->smallText, stEsc, sizeof( stEsc ) );

	n = snprintf(
		payload, payloadSz,
		"{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":%d,\"activity\":{\"type\":0,\"details\":\"%s\",\"state\":\"%s\",\"timestamps\":{\"start\":%ld},\"assets\":{\"large_image\":\"%s\",\"large_text\":\"%s\",\"small_image\":\"%s\",\"small_text\":\"%s\"}}},\"nonce\":\"%lu\"}",
		pid, dEsc, sEsc, startTime, card->largeImage, ltEsc, card->smallImage, stEsc, nonce );

	if ( n < 0 || (size_t)n >= payloadSz ) {
		return 0;
	}
	return 1;
}

static inline int SofiaDiscord_BuildClearActivityJson(
	int pid,
	unsigned long nonce,
	char *payload,
	size_t payloadSz ) {
	int n;
	if ( !payload || payloadSz == 0 ) {
		return 0;
	}
	n = snprintf(
		payload, payloadSz,
		"{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":%d,\"activity\":null},\"nonce\":\"%lu\"}",
		pid, nonce );
	if ( n < 0 || (size_t)n >= payloadSz ) {
		return 0;
	}
	return 1;
}

#endif /* CL_SOFIA_DISCORD_MATH_H */
