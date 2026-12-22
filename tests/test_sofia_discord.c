#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../code/sofia/client/cl_sofia_discord_math.h"

static int is_valid_utf8( const char *s ) {
	const unsigned char *p = (const unsigned char *)s;
	while ( *p ) {
		if ( *p < 0x80u ) {
			p += 1;
		} else if ( ( *p & 0xE0u ) == 0xC0u ) {
			if ( ( p[1] & 0xC0u ) != 0x80u ) return 0;
			p += 2;
		} else if ( ( *p & 0xF0u ) == 0xE0u ) {
			if ( ( p[1] & 0xC0u ) != 0x80u || ( p[2] & 0xC0u ) != 0x80u ) return 0;
			p += 3;
		} else if ( ( *p & 0xF8u ) == 0xF0u ) {
			if ( ( p[1] & 0xC0u ) != 0x80u || ( p[2] & 0xC0u ) != 0x80u || ( p[3] & 0xC0u ) != 0x80u ) return 0;
			p += 4;
		} else {
			return 0;
		}
	}
	return 1;
}

static void test_parse_rpc_state( void ) {
	sofiaRpcState_t st;

	assert( SofiaDiscord_ParseRpcState( "escape1|85|MP40|1|3|2|5|0|0|14|0", &st ) == 1 );
	assert( strcmp( st.map, "escape1" ) == 0 );
	assert( st.hp == 85 );
	assert( strcmp( st.weap, "MP40" ) == 0 );
	assert( st.sF == 1 && st.sT == 3 && st.tF == 2 && st.tT == 5 );
	assert( st.isSurv == 0 && st.wave == 0 && st.kills == 14 && st.score == 0 );

	/* Partial input defaults gracefully */
	assert( SofiaDiscord_ParseRpcState( "tram|42|", &st ) == 1 );
	assert( strcmp( st.map, "tram" ) == 0 );
	assert( st.hp == 42 );
	assert( strcmp( st.weap, "None" ) == 0 );

	/* Malformed inputs */
	assert( SofiaDiscord_ParseRpcState( "", &st ) == 0 );
	assert( SofiaDiscord_ParseRpcState( "MENU", &st ) == 0 );
	assert( SofiaDiscord_ParseRpcState( "|100|Luger", &st ) == 0 );
}

static void test_format_map_name( void ) {
	char out[96];

	SofiaDiscord_FormatMapName( "escape1", out, sizeof( out ) );
	assert( strcmp( out, "Ominous Rumors: Escape!" ) == 0 );

	SofiaDiscord_FormatMapName( "ee2", out, sizeof( out ) );
	assert( strcmp( out, "Cursed Sands: Inner City" ) == 0 );

	SofiaDiscord_FormatMapName( "oasis", out, sizeof( out ) );
	assert( strcmp( out, "Siwa Oasis" ) == 0 );

	SofiaDiscord_FormatMapName( "sv_castle", out, sizeof( out ) );
	assert( strcmp( out, "Survival: Castle Wolfenstein" ) == 0 );

	SofiaDiscord_FormatMapName( "realm3", out, sizeof( out ) );
	assert( strcmp( out, "The Dark Army: Dark Realm 3" ) == 0 );

	SofiaDiscord_FormatMapName( "custom_bunker_01", out, sizeof( out ) );
	assert( strcmp( out, "Custom Bunker 01" ) == 0 );
}

static void test_emojis_and_difficulty( void ) {
	assert( strcmp( SofiaDiscord_DifficultyName( 0 ), "Can I Play, Daddy?" ) == 0 );
	assert( strcmp( SofiaDiscord_DifficultyName( 2 ), "Bring 'em On!" ) == 0 );
	assert( strcmp( SofiaDiscord_DifficultyName( 3 ), "I Am Death Incarnate!" ) == 0 );
	assert( strcmp( SofiaDiscord_DifficultyName( 4 ), "Realism" ) == 0 );
	assert( strcmp( SofiaDiscord_DifficultyAssetKey( 4 ), "diff_4" ) == 0 );

	assert( strcmp( SofiaDiscord_HpEmoji( 100 ), "\xE2\x9D\xA4\xEF\xB8\x8F" ) == 0 );
	assert( strcmp( SofiaDiscord_HpEmoji( 50 ), "\xF0\x9F\x92\x9B" ) == 0 );
	assert( strcmp( SofiaDiscord_HpEmoji( 20 ), "\xF0\x9F\xA9\xB8" ) == 0 );
	assert( strcmp( SofiaDiscord_HpEmoji( 0 ), "\xF0\x9F\xAA\xA6" ) == 0 );

	assert( strcmp( SofiaDiscord_WeaponEmoji( "Combat Knife" ), "\xF0\x9F\x94\xAA" ) == 0 );
	assert( strcmp( SofiaDiscord_WeaponEmoji( "Panzerfaust" ), "\xF0\x9F\x92\xA3" ) == 0 );
	assert( strcmp( SofiaDiscord_WeaponEmoji( "Flamethrower" ), "\xF0\x9F\x94\xA5" ) == 0 );
	assert( strcmp( SofiaDiscord_WeaponEmoji( "Venom Gun" ), "\xE2\x9A\xA1" ) == 0 );
	assert( strcmp( SofiaDiscord_WeaponEmoji( "Scoped Mauser" ), "\xF0\x9F\x8E\xAF" ) == 0 );
	assert( strcmp( SofiaDiscord_WeaponEmoji( "MP40" ), "\xF0\x9F\x94\xAB" ) == 0 );
}

static void test_clean_mod_description( void ) {
	char out[96];
	SofiaDiscord_CleanModDescription( "\r\n  ^1Dark ^7Army ^^1  \r\nSecond line\n", out, sizeof( out ) );
	assert( strcmp( out, "Dark Army ^1" ) == 0 );
	assert( is_valid_utf8( out ) );
}

static void test_json_escape_and_utf8_truncation( void ) {
	char out[12];
	/* "ab" + 4-byte emoji + "cd" -> truncating to 11 bytes must not split a 4-byte emoji */
	const char *in = "ab\xF0\x9F\x94\xA5\xF0\x9F\x94\xA5" "cd";
	SofiaDiscord_JsonEscape( in, out, 8 ); /* max 7 bytes: "ab" (2) + 1 emoji (4) = 6, 2nd emoji won't fit */
	assert( is_valid_utf8( out ) );
	assert( strcmp( out, "ab\xF0\x9F\x94\xA5" ) == 0 );

	/* Color stripping + quotes/backslashes + control chars */
	{
		char esc[64];
		SofiaDiscord_JsonEscape( "^1Hello \"World\"\\\n!", esc, sizeof( esc ) );
		assert( strcmp( esc, "Hello \\\"World\\\"\\\\ !" ) == 0 );
		assert( is_valid_utf8( esc ) );
	}
}

static void test_build_card_and_json( void ) {
	sofiaRpcSnapshot_t snap;
	sofiaRpcCard_t card;
	char payload[2048];

	/* 1. Menu with mod */
	memset( &snap, 0, sizeof( snap ) );
	snprintf( snap.rawState, sizeof( snap.rawState ), "MENU" );
	snap.isMod = 1;
	snprintf( snap.modName, sizeof( snap.modName ), "Dark Army" );
	snap.difficulty = 3;
	snap.hasDifficulty = 1;

	SofiaDiscord_BuildCard( &snap, &card );
	assert( strlen( card.details ) <= SOFIA_DISCORD_MAX_FIELD_BYTES );
	assert( strlen( card.state ) <= SOFIA_DISCORD_MAX_FIELD_BYTES );
	assert( is_valid_utf8( card.details ) && is_valid_utf8( card.state ) );
	assert( strcmp( card.largeImage, "menu" ) == 0 );
	assert( strcmp( card.smallImage, "diff_3" ) == 0 );
	assert( SofiaDiscord_BuildSetActivityJson( &card, 1234, 1700000000L, 1, payload, sizeof( payload ) ) == 1 );
	assert( strstr( payload, "\"type\":0" ) != NULL );
	assert( strstr( payload, "\"large_image\":\"menu\"" ) != NULL );

	/* 2. Campaign without secrets/treasure */
	snprintf( snap.rawState, sizeof( snap.rawState ), "ee2|65|Scoped Mauser|0|0|0|0|0|0|22|0" );
	snap.isMod = 0;
	snap.difficulty = 4;
	SofiaDiscord_BuildCard( &snap, &card );
	assert( strstr( card.state, "\xF0\x9F\x94\x8D" ) == NULL );
	assert( strstr( card.state, "\xF0\x9F\x8F\x86" ) == NULL );
	assert( strcmp( card.largeImage, "campaign" ) == 0 );
	assert( strcmp( card.smallImage, "diff_4" ) == 0 );

	/* 3. Survival */
	snprintf( snap.rawState, sizeof( snap.rawState ), "sv_castle|100|Venom Gun|0|0|0|0|1|7|88|12500" );
	SofiaDiscord_BuildCard( &snap, &card );
	assert( strstr( card.details, "Wave 7" ) != NULL );
	assert( strcmp( card.largeImage, "survival" ) == 0 );
	assert( strcmp( card.smallImage, "mode_survival" ) == 0 );
	assert( SofiaDiscord_BuildClearActivityJson( 1234, 2, payload, sizeof( payload ) ) == 1 );
	assert( strstr( payload, "\"activity\":null" ) != NULL );
}

int main( void ) {
	test_parse_rpc_state();
	test_format_map_name();
	test_emojis_and_difficulty();
	test_clean_mod_description();
	test_json_escape_and_utf8_truncation();
	test_build_card_and_json();
	printf( "ALL DISCORD TESTS PASSED\n" );
	return 0;
}
