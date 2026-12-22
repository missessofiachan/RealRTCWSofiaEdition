#ifndef G_SOFIA_ENTITY_MATH_H
#define G_SOFIA_ENTITY_MATH_H

static inline int SofiaEntity_CanSkipDormantRun( int linked, int neverFree,
		int freeAfterEvent, int eventExpired, int event, int unlinkAfterEvent ) {
	return !linked && neverFree && !freeAfterEvent &&
		( !eventExpired || ( !event && !unlinkAfterEvent ) );
}

#endif
