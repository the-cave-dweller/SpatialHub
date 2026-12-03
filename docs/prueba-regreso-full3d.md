# Regreso de YouTube a Full 3D en el Odyssey

Usa la compilación de la rama `runtime-video-profiles`. La prueba compara ese archivo con el binario que realmente ejecuta el servicio. También puedes usar la versión actual como referencia omitiendo `--binary`.

Desde la raíz del repositorio, sustituye la ruta del binario por la de la compilación:

```sh
python3 tools/prueba_regreso_full3d.py --check --binary /path/to/build/spatialhub
```

1. En el Odyssey, activa Full 3D y abre un video de YouTube a pantalla completa. Espera a que el visor muestre el video en 3D. Deja la terminal en el otro monitor para ver todo el Odyssey durante la prueba.
2. Inicia el registro. Mantén la misma resolución, frecuencia y opciones de video al comparar las dos versiones.

   ```sh
   python3 tools/prueba_regreso_full3d.py --binary /path/to/build/spatialhub | tee /tmp/full3d-escape.txt
   ```

3. Escribe `Esc` como método y pulsa Intro cuando lo indique. Enseguida sal del video y observa el Odyssey durante al menos 20 segundos. Reporta con `y`, `n` o `?` si se oscureció **todo** el panel. Si hubo un destello, anota cuántos segundos pasaron desde que saliste. Responde también si el escritorio recuperó el relieve.
4. Repite con otro registro, `/tmp/full3d-close-tab.txt`. Esta vez sal del video cerrando su pestaña o navegando a otra página. Anota cuál de las dos acciones usaste.

En YouTube, una transición compatible conserva el PID del visor y registra `first desktop frame in the same viewer`. El escritorio vuelve a `full3d` con su relieve, fondo y salvapantallas. Los controles y efectos del vídeo se retiran. Si el visor no puede reutilizarse, `keeping the active 3D mode on DP-4` indica que el relevo entre visores mantuvo el monitor en 3D. Un apagado del escalador indica que se restauró el modo del panel. Si aparece `shown again at`, KWin volvió a mostrar la ventana. Confirma el destello mirando el Odyssey durante cada salida.

Si la rama vuelve por la restauración habitual, anota también si estaban activos Movie Mode o el ajuste automático de frecuencia de ShaderBeam. Pueden cambiar la frecuencia que necesita el video.
