#!/bin/bash
# generate_tones.sh
# Crea canciones de prueba (tonos senoidales en MP3) en la carpeta songs/
# para no tener que descargar musica.
#
# Requiere ffmpeg:  sudo apt install ffmpeg
# Uso:              make tones   (desde la carpeta raiz del proyecto)

set -e

SONGS_DIR="songs"
DURATION=20     # segundos

if ! command -v ffmpeg > /dev/null; then
    echo "Falta ffmpeg. Instalalo con: sudo apt install ffmpeg"
    exit 1
fi

mkdir -p "$SONGS_DIR"

# nombre:frecuencia (Hz)
TONES=(
    "La_grave_220Hz:220"
    "Mi_330Hz:330"
    "La_440Hz:440"
    "Mi_agudo_660Hz:660"
    "La_agudo_880Hz:880"
)

for t in "${TONES[@]}"; do
    name="${t%%:*}"
    freq="${t##*:}"
    echo "Generando $SONGS_DIR/$name.mp3"
    ffmpeg -loglevel error -y -f lavfi -i "sine=frequency=$freq:duration=$DURATION" \
        "$SONGS_DIR/$name.mp3"
done

# Barrido de 200 Hz a 2000 Hz: el tono indica en que parte de la cancion se esta (util para probar SEEK)
echo "Generando $SONGS_DIR/Barrido_200-2000Hz.mp3"
ffmpeg -loglevel error -y -f lavfi \
    -i "aevalsrc=sin(2*PI*(200*t+(2000-200)/(2*30)*t*t)):s=44100:d=30" \
    "$SONGS_DIR/Barrido_200-2000Hz.mp3"

echo "Listo:"
ls -lh "$SONGS_DIR"
