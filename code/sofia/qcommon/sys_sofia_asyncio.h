#ifndef SYS_SOFIA_ASYNCIO_H
#define SYS_SOFIA_ASYNCIO_H

#include <stddef.h>

typedef enum {
	SOFIA_SCREENSHOT_TGA = 0
} sofiaScreenshotFmt_t;

int Sys_SofiaAsyncIO_WriteAtomic( void *ownedBuf, size_t len, const char *tmpPath, const char *dstPath );
int Sys_SofiaAsyncIO_AppendFile( void *ownedBuf, size_t len, const char *dstPath );
int Sys_SofiaAsyncIO_EncodeScreenshot(
	void *ownedPixels,
	int width,
	int height,
	int channels,
	sofiaScreenshotFmt_t fmt,
	const char *dstPath );
void Sys_SofiaAsyncIO_Flush( void );
void Sys_SofiaAsyncIO_FlushAndShutdown( void );

#endif /* SYS_SOFIA_ASYNCIO_H */
