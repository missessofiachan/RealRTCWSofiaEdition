#ifndef BG_SOFIA_INPUT_BUFFER_MATH_H
#define BG_SOFIA_INPUT_BUFFER_MATH_H

#include <string.h>

#define SOFIA_INPUT_BUFFER_WINDOW_MS 120

typedef struct {
	int lastCmdTime;
	int prevUpMove;
	int prevAttack;
	int prevAttack2;
	int prevReload;
	int prevQuickGren;
	int prevWeaponCmd;
	int jumpExpireMs;
	int fireExpireMs;
	int attack2ExpireMs;
	int reloadExpireMs;
	int quickGrenExpireMs;
	int switchWeapon;
	int switchExpireMs;
} sofiaInputBufferState_t;

static inline void SofiaInputBuffer_Reset( sofiaInputBufferState_t *st ) {
	if ( !st ) {
		return;
	}
	memset( st, 0, sizeof( *st ) );
}

static inline int SofiaInputBuffer_HasActive( int expireMs, int nowMs ) {
	return expireMs > 0 && nowMs <= expireMs;
}

static inline int SofiaInputBuffer_Consume( int *expireMs, int nowMs ) {
	if ( !expireMs || !SofiaInputBuffer_HasActive( *expireMs, nowMs ) ) {
		return 0;
	}
	*expireMs = 0;
	return 1;
}

static inline void SofiaInputBuffer_Record(
	sofiaInputBufferState_t *st,
	int nowMs,
	int health,
	int respawned,
	int upPressed,
	int attackPressed,
	int attack2Pressed,
	int reloadPressed,
	int quickGrenPressed,
	int weaponCmd,
	int currentWeapon,
	int allowFireBuffer,
	int windowMs ) {
	if ( !st ) {
		return;
	}
	if ( nowMs < st->lastCmdTime || ( st->lastCmdTime > 0 && nowMs - st->lastCmdTime > 2000 ) ) {
		SofiaInputBuffer_Reset( st );
	}
	if ( health <= 0 || respawned ) {
		SofiaInputBuffer_Reset( st );
		st->lastCmdTime = nowMs;
		return;
	}

	if ( upPressed && !st->prevUpMove ) {
		st->jumpExpireMs = nowMs + windowMs;
	}
	if ( allowFireBuffer && attackPressed && !st->prevAttack ) {
		st->fireExpireMs = nowMs + windowMs;
	}
	if ( attack2Pressed && !st->prevAttack2 ) {
		st->attack2ExpireMs = nowMs + windowMs;
	}
	if ( reloadPressed && !st->prevReload ) {
		st->reloadExpireMs = nowMs + windowMs;
		st->fireExpireMs = 0;
	}
	if ( quickGrenPressed && !st->prevQuickGren ) {
		st->quickGrenExpireMs = nowMs + windowMs;
	}
	if ( weaponCmd > 0 && weaponCmd != currentWeapon && weaponCmd != st->prevWeaponCmd ) {
		st->switchWeapon = weaponCmd;
		st->switchExpireMs = nowMs + windowMs;
		st->fireExpireMs = 0;
		st->reloadExpireMs = 0;
	}

	st->prevUpMove = upPressed ? 1 : 0;
	st->prevAttack = attackPressed ? 1 : 0;
	st->prevAttack2 = attack2Pressed ? 1 : 0;
	st->prevReload = reloadPressed ? 1 : 0;
	st->prevQuickGren = quickGrenPressed ? 1 : 0;
	st->prevWeaponCmd = weaponCmd;
	st->lastCmdTime = nowMs;
}

#endif
