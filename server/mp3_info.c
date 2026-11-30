/*
 * mp3_info.c
 * Indice de un MP3: en que byte empieza cada segundo de audio.
 *
 * Un MP3 es una sucesion de "frames". Cada frame empieza con 4 bytes de
 * encabezado; los primeros 11 bits estan en 1 (sincronismo) y despues vienen
 * la version, la capa, el bitrate, la frecuencia de muestreo y el relleno:
 *
 *   byte 1        byte 2        byte 3
 *   1111 1111     111V VLL.     BBBB FFP.      V = version, L = capa,
 *                                              B = bitrate, F = frecuencia,
 *                                              P = relleno (1 byte mas)
 *
 * Todos los frames duran lo mismo (1152 muestras en MPEG1, 576 en MPEG2), pero
 * cada uno puede tener otro bitrate y entonces otro tamanio:
 *   - CBR (bitrate constante): todos los frames miden lo mismo.
 *   - VBR (bitrate variable): cada frame usa el bitrate que necesita, asi que
 *     un segundo de silencio ocupa menos bytes que uno de bateria.
 *
 * Por eso no hay una cuenta fija para saber en que byte esta un segundo. Se
 * recorren todos los frames (solo el encabezado de cada uno, saltando el
 * audio), sumando su duracion, y se anota en que byte empieza cada segundo:
 *
 *   segundo:   0      1      2      3    ...
 *   byte:     45   7268  15523  23104    ...    (offsets[])
 *
 * Dentro de un segundo se interpola. Asi la duracion y las posiciones son
 * exactas en CBR y en VBR. Para una cancion de 4 minutos el indice ocupa unos
 * 2 KB y se arma en milisegundos.
 *
 * Antes del primer frame puede haber un tag ID3v2 (titulo, artista, ...) que
 * hay que saltear: empieza con "ID3" y su largo esta en los bytes 6 a 9.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mp3_info.h"

#define SEARCH_LIMIT 65536  /* Cuantos bytes buscar el primer frame como maximo */

/* Bitrates en kbps segun el indice, para MP3 (capa III) */
static const int bitrates_mpeg1[16] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0 };
static const int bitrates_mpeg2[16] = { 0,  8, 16, 24, 32, 40, 48, 56,  64,  80,  96, 112, 128, 144, 160, 0 };

/* Frecuencias de muestreo de MPEG1 (MPEG2 es la mitad y MPEG2.5 la cuarta parte) */
static const int rates_mpeg1[4] = { 44100, 48000, 32000, 0 };

/* Lee el encabezado de 4 bytes 'h'. Si es un frame MP3 valido devuelve su
 * tamanio en bytes y deja en *rate la frecuencia de muestreo y en *samples las
 * muestras que trae. Si no es un frame valido devuelve 0. */
static int frame_info(const unsigned char *h, int *rate, int *samples)
{
    if (h[0] != 0xFF || (h[1] & 0xE0) != 0xE0)
        return 0;                                   /* No hay sincronismo */

    int version = (h[1] >> 3) & 0x03;   /* 3 = MPEG1, 2 = MPEG2, 0 = MPEG2.5, 1 = invalido */
    int layer   = (h[1] >> 1) & 0x03;   /* 1 = capa III (MP3) */
    int b_index = (h[2] >> 4) & 0x0F;   /* Indice de bitrate */
    int r_index = (h[2] >> 2) & 0x03;   /* Indice de frecuencia */
    int padding = (h[2] >> 1) & 0x01;   /* 1 = el frame tiene un byte de relleno */

    if (version == 1 || layer != 1 || b_index == 0 || b_index == 15 || r_index == 3)
        return 0;

    int kbps = version == 3 ? bitrates_mpeg1[b_index] : bitrates_mpeg2[b_index];
    *rate    = rates_mpeg1[r_index] >> (version == 3 ? 0 : version == 2 ? 1 : 2);
    *samples = version == 3 ? 1152 : 576;

    /* Tamanio = (muestras / 8) * bitrate / frecuencia + relleno
     * (por ejemplo 144 * 128000 / 44100 = 417 bytes) */
    return (*samples / 8) * kbps * 1000 / *rate + padding;
}

/* Agrega un elemento al final de offsets (agranda el arreglo si hace falta) */
static int add_offset(mp3_index_t *index, int *capacity, long byte)
{
    if (index->count == *capacity) {
        int new_capacity = *capacity ? *capacity * 2 : 256;
        long *p = realloc(index->offsets, new_capacity * sizeof(long));
        if (p == NULL)
            return -1;
        index->offsets = p;
        *capacity = new_capacity;
    }
    index->offsets[index->count++] = byte;
    return 0;
}

void mp3_index_build(const char *path, mp3_index_t *index)
{
    unsigned char h[10];
    long pos = 0;
    double t = 0;           /* Segundo en el que empieza el frame actual */
    int rate, samples, size, capacity = 0, found = 0, error = 0;
    FILE *f;

    memset(index, 0, sizeof(*index));
    if ((f = fopen(path, "rb")) == NULL)
        return;

    /* Si tiene tag ID3v2, se saltea (el largo esta en 4 bytes de 7 bits) */
    if (fread(h, 1, 10, f) == 10 && h[0] == 'I' && h[1] == 'D' && h[2] == '3')
        pos = 10 + ((h[6] & 0x7F) << 21 | (h[7] & 0x7F) << 14 |
                    (h[8] & 0x7F) << 7  | (h[9] & 0x7F));

    /* Busca el primer frame: avanza de a un byte hasta encontrar un encabezado valido */
    for (long i = 0; i < SEARCH_LIMIT; i++, pos++) {
        fseek(f, pos, SEEK_SET);
        if (fread(h, 1, 4, f) != 4)
            break;
        if (frame_info(h, &rate, &samples) > 0) {
            found = 1;
            break;
        }
    }

    /* Recorre los frames: lee el encabezado, anota el byte si empieza un
     * segundo nuevo, suma su duracion y salta al siguiente. Termina al llegar
     * al final del archivo o a algo que no es un frame (por ejemplo, un tag
     * ID3v1 al final). */
    while (found && !error && fseek(f, pos, SEEK_SET) == 0 && fread(h, 1, 4, f) == 4 &&
           (size = frame_info(h, &rate, &samples)) > 0) {
        while (!error && index->count <= t)     /* Empieza el segundo 'count' */
            error = add_offset(index, &capacity, pos) == -1;
        t   += (double)samples / rate;
        pos += size;
    }
    fclose(f);

    if (error || index->count == 0 || t <= 0) {
        mp3_index_free(index);
        return;
    }
    index->duration = t;
    index->end      = pos;
}

void mp3_index_free(mp3_index_t *index)
{
    free(index->offsets);
    memset(index, 0, sizeof(*index));
}

/* Limites del segundo k: empieza en (offsets[k], k) y termina en el
 * comienzo del segundo siguiente (o en el final de la cancion) */
static void second_bounds(const mp3_index_t *index, int k, long *next_byte, double *next_sec)
{
    if (k + 1 < index->count) {
        *next_byte = index->offsets[k + 1];
        *next_sec  = k + 1;
    } else {
        *next_byte = index->end;
        *next_sec  = index->duration;
    }
}

long mp3_byte_of_second(const mp3_index_t *index, double sec)
{
    long next_byte;
    double next_sec;

    if (index->count == 0)
        return 0;
    if (sec <= 0)
        return index->offsets[0];
    if (sec >= index->duration)
        return index->end;

    int k = (int)sec;                   /* Segundo entero y fraccion dentro de el */
    if (k >= index->count)              /* Ultimos milisegundos, despues del ultimo frame anotado */
        k = index->count - 1;
    second_bounds(index, k, &next_byte, &next_sec);
    double fraction = (sec - k) / (next_sec - k);
    return index->offsets[k] + (long)(fraction * (next_byte - index->offsets[k]));
}

double mp3_second_of_byte(const mp3_index_t *index, long byte)
{
    long next_byte;
    double next_sec;
    int low = 0, high;

    if (index->count == 0 || byte <= index->offsets[0])
        return 0;
    if (byte >= index->end)
        return index->duration;

    /* Busqueda binaria: el ultimo segundo que empieza antes de 'byte' */
    high = index->count - 1;
    while (low < high) {
        int mid = (low + high + 1) / 2;
        if (index->offsets[mid] <= byte)
            low = mid;
        else
            high = mid - 1;
    }

    second_bounds(index, low, &next_byte, &next_sec);
    if (next_byte <= index->offsets[low])
        return low;
    return low + (double)(byte - index->offsets[low]) / (next_byte - index->offsets[low]) * (next_sec - low);
}
