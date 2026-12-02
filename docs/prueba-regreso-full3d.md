# Regreso de YouTube a Full 3D en el Odyssey

Usa la compilación de la rama `runtime-video-profiles`. La prueba compara ese archivo con el binario que realmente ejecuta el servicio. También puedes usar la versión actual como referencia omitiendo `--binary`.

Desde la raíz del repositorio, sustituye la ruta del binario por la de la compilación:

```sh
python3 tools/prueba_regreso_full3d.py --check --binary /ruta/a/build/odysseyvk
```

1. En el Odyssey, activa Full 3D y abre un video de YouTube a pantalla completa. Espera a que el visor muestre el video en 3D. Deja la terminal en el otro monitor para ver todo el Odyssey durante la prueba.
2. Inicia el registro. Mantén la misma resolución, frecuencia y opciones de video al comparar las dos versiones.

   ```sh
   python3 tools/prueba_regreso_full3d.py --binary /ruta/a/build/odysseyvk | tee /tmp/odyssey-esc.txt
   ```

3. Escribe `Esc` como método y pulsa Intro cuando lo indique. Enseguida sal del video y observa el Odyssey durante al menos 20 segundos. Reporta con `y`, `n` o `?` si se oscureció **todo** el panel. Si hubo un destello, anota cuántos segundos pasaron desde que saliste. Responde también si el escritorio recuperó el relieve.
4. Repite con otro registro, `/tmp/odyssey-pestana.txt`. Esta vez sal del video cerrando su pestaña o navegando a otra página. Anota cuál de las dos acciones usaste.

El resultado esperado en una transición compatible es que el registro muestre `keeping the active 3D mode on DP-4` y el primer cuadro del visor de escritorio. Al terminar, debe volver a `full3d`, con el relieve visible y sin destello. Si el registro muestra que el escalador se apagó o que cambió el modo, el monitor pasó por una restauración. Si se ve negro junto a `shown again at`, el visor volvió a mostrar su ventana. Compara el tiempo de cada evento con tu observación. El registro mide lo que hizo el programa. El destello físico se confirma mirando el panel.

Si la rama vuelve por la restauración habitual, anota también si estaban activos Movie Mode o el ajuste automático de frecuencia de ShaderBeam. Pueden cambiar la frecuencia que necesita el video.
