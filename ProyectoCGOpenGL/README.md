Proyecto final de Gráficos por Computadora desarrollado en **C++** con **OpenGL 3.3 Core Profile**, **GLFW**, **GLAD**, **GLM** y **TinyGLTF**.

---

## Arquitectura del Código y Comunicación entre Módulos

El núcleo de renderizado está organizado en `main.cpp` mediante estructuras de datos y funciones especializadas que se comunican con los *shaders* en GPU a través de variables *uniform* y buffers de vértices (`VAO`, `VBO`, `EBO`):

1. **Gestión de Shaders (`litShader`, `skyShader`, `unlitShader`):**
   - **`litShader`**: Aplica el modelo de iluminación **Phong** por fragmento (componentes ambiental, difusa y especular) junto con el mapeo de texturas difusas (`sampler2D`).
   - **`skyShader`**: Renderiza el entorno inmersivo de bosque en 360° mediante un `samplerCube` (*Cubemap* de 6 caras `.png`).
   - **`unlitShader`**: Dibuja primitivas vectoriales sin iluminación, utilizado para visualizar el trazado de la curva de Bézier.

2. **Carga de Modelos 3D GLTF (`struct PrimitiveMesh` y `loadGLTFModel`):**
   - Utiliza la librería **TinyGLTF** junto con `stb_image` para leer el archivo binario `Model/Puma.glb`.
   - Recorre cada malla y primitiva del modelo, almacenando sus buffers (`VAO`, `VBO`, `EBO`), conteo de índices e ID de textura en un vector de estructuras `PrimitiveMesh` que luego recorre el bucle principal de renderizado.

3. **Transformaciones y Matrices (`model`, `view`, `projection`):**
   - En cada fotograma, el bucle principal construye la matriz `model` del personaje encadenando traslación (`glm::translate`), rotación en eje Y (`pumaYaw` + `pumaSpin`), inclinación lateral en eje Z (`pumaRoll`) y escalado (`glm::scale`).
   - Las matrices `model`, `view` y `projection` se envían en tiempo real al *Vertex Shader* mediante `glUniformMatrix4fv`.

4. **Curva de Bézier Cúbica (`calcularBezier` y `calcularTangenteBezier`):**
   - Evalúa paramétricamente una curva cúbica definida por 4 puntos de control ($P_0, P_1, P_2, P_3$) para generar su geometría (`GL_LINE_STRIP`) y animar el desplazamiento automático del puma.
   - Calcula la primera derivada (vector tangente) en cada instante $t$ para orientar automáticamente el modelo en la dirección del recorrido.

5. **Cámara Orbital en Tercera Persona y Entradas (`processInput`, `mouse_callback`, `scroll_callback`):**
   - Calcula la posición de la cámara en coordenadas esféricas alrededor del personaje (`glm::lookAt`) y la proyección en perspectiva (`glm::perspective`), sincronizando los eventos de teclado y ratón mediante *callbacks* de GLFW.

---

## Estructura de Ramas (Git)

- **`main`**: Rama principal con la versión estable e integrada del proyecto completo.
- **`feature/camara-controles`**: Implementación de la cámara orbital en tercera persona, zoom y controles de desplazamiento por teclado y mouse.
- **`feature/phong-bezier`**: Integración del *shader* con iluminación Phong, cargador de modelos `.glb` con TinyGLTF y recorrido automático sobre la curva de Bézier.

---

## Controles de Ejecución

| Entrada | Acción |
| :--- | :--- |
| **`W` / `S`** | Avanzar y retroceder el puma en dirección frontal. |
| **`A` / `D`** | Girar a izquierda/derecha con inclinación lateral (*roll*). |
| **`Q` / `E`** | Elevar o descender en el eje vertical (Y). |
| **`B`** | Activar / desactivar el piloto automático sobre la **Curva de Bézier**. |
| **`R`** | Rotar el modelo continuamente sobre su propio eje vertical. |
| **Mouse** | Orbitar la cámara 360° y mirar arriba/abajo alrededor del modelo. |
| **Rueda / `Z` / `X`** | Alejar o acercar el zoom de la cámara. |
| **`ESC`** | Cerrar la ventana y finalizar el programa. |