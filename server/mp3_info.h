/*
 * mp3_info.h
 * Calcula el bitrate promedio de un archivo MP3 (para pasar de bytes a segundos).
 */
#ifndef MP3_INFO_H
#define MP3_INFO_H

/* Devuelve el bitrate promedio en kbps (por ejemplo 128.0, o 63.5 en un VBR),
 * o 0 si no se pudo leer. Sirve para MP3 de bitrate constante y variable. */
double mp3_bitrate_kbps(const char *path);

#endif
