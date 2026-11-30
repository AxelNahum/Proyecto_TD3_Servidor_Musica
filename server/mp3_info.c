/*
 * mp3_info.c
 * Calcula el bitrate PROMEDIO de un MP3 recorriendo todos sus frames.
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
 *   - VBR (bitrate variable): cada frame usa el bitrate que necesita.
 *
 * Por eso no alcanza con mirar el primer frame: se recorren todos (solo el
 * encabezado de cada uno, saltando el audio) contando su duracion. Con la
 * duracion real y el tamanio del archivo sale el bitrate promedio, que es el
 * que usa el servidor para pasar de segundos a bytes (duracion, SEEK, envio a
 * ritmo y salas). En CBR da lo mismo que el primer frame.
 *
 * Antes del primer frame puede haber un tag ID3v2 (titulo, artista, ...) que
 * hay que saltear: empieza con "ID3" y su largo esta en los bytes 6 a 9.
 */
#include <stdio.h>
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

double mp3_bitrate_kbps(const char *path)
{
    unsigned char h[10];
    long pos = 0, file_size, frames = 0;
    double seconds = 0;
    int rate, samples, size, found = 0;
    FILE *f;

    if ((f = fopen(path, "rb")) == NULL)
        return 0;

    fseek(f, 0, SEEK_END);
    file_size = ftell(f);
    fseek(f, 0, SEEK_SET);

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

    /* Recorre los frames: lee el encabezado, suma su duracion y salta al siguiente.
     * Termina al llegar al final del archivo o a algo que no es un frame
     * (por ejemplo, un tag ID3v1 al final). */
    while (found && fseek(f, pos, SEEK_SET) == 0 && fread(h, 1, 4, f) == 4 &&
           (size = frame_info(h, &rate, &samples)) > 0) {
        frames++;
        seconds += (double)samples / rate;
        pos += size;
    }

    fclose(f);

    if (frames == 0 || seconds <= 0)
        return 0;
    return file_size * 8.0 / seconds / 1000;    /* kbps promedio */
}
