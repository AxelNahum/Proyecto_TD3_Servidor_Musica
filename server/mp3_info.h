/*
 * mp3_info.h
 * Indice de un archivo MP3: en que byte empieza cada segundo de audio.
 * Lo usa el servidor para pasar de segundos a bytes y al reves (duracion,
 * SEEK, envio a ritmo y salas), tanto en MP3 de bitrate constante (CBR) como
 * variable (VBR).
 */
#ifndef MP3_INFO_H
#define MP3_INFO_H

typedef struct {
    double duration;    /* Duracion en segundos (0 = no se pudo leer el MP3) */
    long  *offsets;     /* offsets[k] = byte donde empieza el segundo k */
    int    count;       /* Cantidad de elementos de offsets */
    long   end;         /* Byte donde termina el ultimo frame */
} mp3_index_t;

/* Recorre los frames del MP3 y arma el indice. Si no se puede leer, deja la
 * duracion en 0 (la cancion se manda igual, pero sin duracion ni SEEK). */
void mp3_index_build(const char *path, mp3_index_t *index);

/* Libera el indice */
void mp3_index_free(mp3_index_t *index);

/* Byte del archivo donde esta el segundo 'sec' */
long mp3_byte_of_second(const mp3_index_t *index, double sec);

/* Segundo de audio al que corresponde el byte 'byte' del archivo */
double mp3_second_of_byte(const mp3_index_t *index, long byte);

#endif
