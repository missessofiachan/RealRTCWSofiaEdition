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
	/* Base Game */
	{ "escape1", "Escape! - Part 1" },
	{ "escape2", "Escape! - Part 2" },
	{ "tram", "Tram Ride" },
	{ "village1", "Village" },
	{ "crypt1", "Catacombs" },
	{ "crypt2", "Crypt" },
	{ "church", "The Defiled Church" },
	{ "boss1", "The Dark Secret" },
	{ "forest", "Forest Compound" },
	{ "rocket", "Rocket Base" },
	{ "baseout", "Radar Installation" },
	{ "assault", "Air Base Assault" },
	{ "sfm", "Kugelstadt" },
	{ "factory", "The Bombed Factory" },
	{ "trainyard", "The Trainyards" },
	{ "swf", "Secret Weapons Facility" },
	{ "norway", "Ice Station Norway" },
	{ "xlabs", "X-Labs" },
	{ "boss2", "Super Soldier" },
	{ "dam", "Bramburg Dam" },
	{ "village2", "Paderborn Village" },
	{ "chateau", "Chateau Schufstaffel" },
	{ "dark", "Unhallowed Ground" },
	{ "dig", "The Dig" },
	{ "castle", "Return to Castle Wolfenstein" },
	{ "end", "Heinrich" },

	/* PS2 / Xbox (Extended Edition / Cursed Sands) */
	{ "intro", "Ras El-Hadid (Intro)" },
	{ "ee1", "Ras El-Hadid" },
	{ "ee2", "Cursed Sands" },
	{ "ee3", "The Oasis" },
	{ "ee4", "Tomb of the Ancients" },
	{ "ee5", "The Excavation" },
	{ "ee6", "Temple of Chaos" },
	{ "ee7", "Heart of Darkness" },
	{ "karsiah", "Karsiah (Cursed Sands)" },

	/* Enemy Territory SP */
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

	/* Survival */
	{ "sv_barn", "Survival: Barn" },
	{ "sv_boss1", "Survival: Crypt" },
	{ "sv_castle", "Survival: Castle" },
	{ "sv_crypt1", "Survival: Catacombs" },
	{ "sv_dig", "Survival: Dig" },
	{ "sv_escape2", "Survival: Escape" },
	{ "sv_karsiah", "Survival: Karsiah" },
	{ "sv_kugelstadt", "Survival: Kugelstadt" },
	{ "sv_norway", "Survival: Norway" },
	{ "sv_river_outpost", "Survival: River Outpost" },
	{ "sv_safe", "Survival: Safehouse" },
	{ "sv_ee1", "Survival: Ras El-Hadid" },
	{ "sv_ee2", "Survival: Cursed Sands" },
	{ "sv_ee3", "Survival: The Oasis" },
	{ "sv_ee4", "Survival: Tomb" },
	{ "sv_ee5", "Survival: Excavation" },
	{ "sv_ee6", "Survival: Temple" },
	{ "sv_ee7", "Survival: Heart of Darkness" },

	{ NULL, NULL } };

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
		const char *hpEmoji = SofiaDiscord_HpEmoji( st.hp );
		const char *weapEmoji = SofiaDiscord_WeaponEmoji( st.weap );

		SofiaDiscord_FormatMapName( st.map, prettyMap, sizeof( prettyMap ) );
		snprintf( card->contextKey, sizeof( card->contextKey ),
				  "%d:%s:%d:%s:%d", st.isSurv ? 1 : 0, st.map, snap->isMod ? 1 : 0, snap->modName, snap->difficulty );

		if ( st.isSurv ) {
			snprintf( card->details, sizeof( card->details ),
					  "\xF0\x9F\x8C\x8A Wave %d \xE2\x80\xA2 %s", st.wave, prettyMap );
			snprintf( card->state, sizeof( card->state ),
					  "%s %d%% \xE2\x80\xA2 %s %s \xE2\x80\xA2 \xE2\x98\xA0\xEF\xB8\x8F %d \xE2\x80\xA2 \xE2\xAD\x90 %d",
					  hpEmoji, st.hp, weapEmoji, st.weap, st.kills, st.score );
			SofiaDiscord_StrlcpyUtf8( card->largeImage, "survival", sizeof( card->largeImage ) );
			SofiaDiscord_StrlcpyUtf8( card->smallImage, "mode_survival", sizeof( card->smallImage ) );
			snprintf( card->smallText, sizeof( card->smallText ),
					  "\xF0\x9F\x8C\x8A Survival Mode \xE2\x80\xA2 %s %s", diffEmoji, diffName );
		} else {
			if ( snap->isMod && snap->modName[0] ) {
				snprintf( card->details, sizeof( card->details ),
						  "\xF0\x9F\x97\xBA\xEF\xB8\x8F %s \xE2\x80\xA2 \xF0\x9F\x93\xA6 %s",
						  prettyMap, snap->modName );
			} else {
				snprintf( card->details, sizeof( card->details ),
						  "\xF0\x9F\x97\xBA\xEF\xB8\x8F %s", prettyMap );
			}

			snprintf( card->state, sizeof( card->state ),
					  "%s %d%% \xE2\x80\xA2 %s %s \xE2\x80\xA2 \xE2\x98\xA0\xEF\xB8\x8F %d",
					  hpEmoji, st.hp, weapEmoji, st.weap, st.kills );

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
