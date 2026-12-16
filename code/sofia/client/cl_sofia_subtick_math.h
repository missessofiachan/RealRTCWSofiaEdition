#ifndef CL_SOFIA_SUBTICK_MATH_H
#define CL_SOFIA_SUBTICK_MATH_H

/*
 * Pure math/state helpers for subtick-accurate burst and semi-auto snap.
 */

static inline int SofiaSubtick_ShouldTriggerFlush( int curAttack, int prevAttack, int curWButtons, int prevWButtons ) {
	/* Flush primary press/release (shot + cooked-grenade throw) and new alt-fire/zoom press */
	if ( curAttack != prevAttack || ( curWButtons & ~prevWButtons ) != 0 ) {
		return 1;
	}
	return 0;
}

/*
 * Returns:
 *   1  -> flush packet now
 *   0  -> wait (rate-limited by minFlushMs)
 *  -1  -> clear pending state (already sent in normal packet or expired past maxAgeMs)
 */
static inline int SofiaSubtick_CanFlushNow(
	int realtime,
	int pendingTime,
	int *lastFlushTime,
	int outgoingSeq,
	int pendingSeq,
	int minFlushMs,
	int maxAgeMs ) {
	int age = realtime - pendingTime;
	if ( outgoingSeq != pendingSeq || age < 0 || age > maxAgeMs ) {
		return -1;
	}

	if ( lastFlushTime ) {
		if ( realtime < *lastFlushTime ) {
			*lastFlushTime = realtime - minFlushMs;
		}
		if ( realtime - *lastFlushTime < minFlushMs ) {
			return 0;
		}
	}

	return 1;
}

#endif /* CL_SOFIA_SUBTICK_MATH_H */
