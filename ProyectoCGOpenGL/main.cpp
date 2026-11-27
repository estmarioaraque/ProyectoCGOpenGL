// ==============================================================================
// PROYECTO FINAL - BOSQUE 360° (.PNG), GLTF TEXTURIZADO, PHONG, BÉZIER Y 3RA PERSONA
// ==============================================================================

#define _CRT_SECURE_NO_WARNINGS

#pragma warning(push, 0)
#include <iostream>
#include <vector>
#include <string>
#include <cmath>
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define TINYGLTF_IMPLEMENTATION
#include <tinygltf/tiny_gltf.h>
#pragma warning(pop)

// ==============================================================================
// 1. SHADERS (PHONG CON TEXTURA GLTF + SKYBOX 360°)
// ==============================================================================
const char* litVertexShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoord;

out vec3 FragPos;
out vec3 Normal;
out vec2 TexCoord;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

void main() {
    FragPos = vec3(model * vec4(aPos, 1.0));
    Normal = mat3(transpose(inverse(model))) * aNormal;
    TexCoord = aTexCoord;
    gl_Position = projection * view * vec4(FragPos, 1.0);
}
)";

const char* litFragmentShader = R"(
#version 330 core
out vec4 FragColor;

in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoord;

uniform vec3 lightPos;
uniform vec3 viewPos;
uniform vec3 lightColor;
uniform vec3 objectColor;
uniform sampler2D diffuseMap;
uniform bool hasTexture;

void main() {
    vec3 baseColor = hasTexture ? texture(diffuseMap, TexCoord).rgb : objectColor;

    // --- MODELO DE ILUMINACIÓN PHONG ---
    // 1. Ambiental
    float ambientStrength = 0.45;
    vec3 ambient = ambientStrength * lightColor;

    // 2. Difusa (Luz puntual + luz solar del bosque)
    vec3 norm = normalize(Normal);
    vec3 lightDir = normalize(lightPos - FragPos);
    vec3 sunDir = normalize(vec3(0.3, 1.0, 0.4));
    float diff = max(dot(norm, lightDir), 0.0) + max(dot(norm, sunDir), 0.0) * 0.65;
    vec3 diffuse = diff * lightColor;

    // 3. Especular
    float specularStrength = 0.6;
    vec3 viewDir = normalize(viewPos - FragPos);
    vec3 reflectDir = reflect(-lightDir, norm);
    float spec = pow(max(dot(viewDir, reflectDir), 0.0), 32);
    vec3 specular = specularStrength * spec * lightColor;

    vec3 result = (ambient + diffuse + specular) * baseColor;
    FragColor = vec4(result, 1.0);
}
)";

const char* skyboxVertexShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
out vec3 TexCoords;
uniform mat4 projection;
uniform mat4 view;
void main() {
    TexCoords = aPos;
    vec4 pos = projection * view * vec4(aPos, 1.0);
    gl_Position = pos.xyww;
}
)";

const char* skyboxFragmentShader = R"(
#version 330 core
out vec4 FragColor;
in vec3 TexCoords;
uniform samplerCube skybox;
void main() {
    FragColor = texture(skybox, TexCoords);
}
)";

const char* unlitVertexShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
uniform mat4 model; uniform mat4 view; uniform mat4 projection;
void main() { gl_Position = projection * view * model * vec4(aPos, 1.0); }
)";
const char* unlitFragmentShader = R"(
#version 330 core
out vec4 FragColor; uniform vec3 color;
void main() { FragColor = vec4(color, 1.0); }
)";

// ==============================================================================
// 2. CURVA DE BÉZIER CÚBICA Y SU DERIVADA (PARA ORIENTAR AL PUMA)
// ==============================================================================
const glm::vec3 P0(-10.0f, -1.2f, -6.0f);
const glm::vec3 P1(-4.0f, 1.5f, 6.0f);
const glm::vec3 P2(4.0f, -1.5f, 6.0f);
const glm::vec3 P3(10.0f, -0.5f, -6.0f);

glm::vec3 calcularBezier(float t) {
    float u = 1.0f - t;
    return (u * u * u * P0) + (3.0f * u * u * t * P1) + (3.0f * u * t * t * P2) + (t * t * t * P3);
}

glm::vec3 calcularTangenteBezier(float t) {
    float u = 1.0f - t;
    glm::vec3 deriv = 3.0f * u * u * (P1 - P0) + 6.0f * u * t * (P2 - P1) + 3.0f * t * t * (P3 - P2);
    return glm::length(deriv) > 0.0001f ? glm::normalize(deriv) : glm::vec3(0.0f, 0.0f, 1.0f);
}

// ==============================================================================
// 3. ESTADO DEL PUMA (3RA PERSONA) Y CÁMARA ORBITAL EXTENDIDA
// ==============================================================================
glm::vec3 pumaPos = glm::vec3(0.0f, -1.2f, 0.0f);
float pumaYaw = 0.0f;        // Hacia dónde mira el puma (grados)
float pumaRoll = 0.0f;       // Inclinación lateral al doblar izquierda/derecha
float pumaSpin = 0.0f;       // Rotación extra con tecla R
bool modoBezierAuto = false; // Tecla B para alternar entre control manual y Bézier
bool bKeyPressed = false;

// Cámara en tercera persona (más alejada por defecto)
float camYaw = 180.0f;
float camPitch = 16.0f;
float camDistance = 12.0f;   // Distancia inicial extendida
bool firstMouse = true;
float lastX = 640.0f, lastY = 360.0f;

float deltaTime = 0.0f, lastFrame = 0.0f;

void mouse_callback(GLFWwindow* window, double xposIn, double yposIn) {
    float xpos = static_cast<float>(xposIn);
    float ypos = static_cast<float>(yposIn);
    if (firstMouse) { lastX = xpos; lastY = ypos; firstMouse = false; }

    float xoffset = (xpos - lastX) * 0.15f;
    float yoffset = (ypos - lastY) * 0.15f; // Positivo al bajar el mouse, negativo al subirlo
    lastX = xpos; lastY = ypos;

    camYaw -= xoffset;
    camPitch = glm::clamp(camPitch + yoffset, -65.0f, 75.0f);
}

void scroll_callback(GLFWwindow* window, double xoffset, double yoffset) {
    camDistance = glm::clamp(camDistance - static_cast<float>(yoffset) * 1.2f, 4.0f, 35.0f);
}

void processInput(GLFWwindow* window) {
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    // Alejar (Z) o acercar (X) cámara con teclado además de la rueda del mouse
    if (glfwGetKey(window, GLFW_KEY_Z) == GLFW_PRESS)
        camDistance = glm::clamp(camDistance + 12.0f * deltaTime, 4.0f, 35.0f);
    if (glfwGetKey(window, GLFW_KEY_X) == GLFW_PRESS)
        camDistance = glm::clamp(camDistance - 12.0f * deltaTime, 4.0f, 35.0f);

    // Alternar modo Bézier automático con tecla B
    if (glfwGetKey(window, GLFW_KEY_B) == GLFW_PRESS && !bKeyPressed) {
        modoBezierAuto = !modoBezierAuto;
        bKeyPressed = true;
    }
    if (glfwGetKey(window, GLFW_KEY_B) == GLFW_RELEASE) {
        bKeyPressed = false;
    }

    // Rotación extra con tecla R
    if (glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS) {
        pumaSpin += 120.0f * deltaTime;
    }

    if (!modoBezierAuto) {
        float moveSpeed = 7.0f * deltaTime;
        float turnSpeed = 110.0f * deltaTime;
        float targetRoll = 0.0f;

        // Girar e inclinar a izquierda (A) y derecha (D)
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) {
            pumaYaw += turnSpeed;
            targetRoll = -22.0f;
        }
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) {
            pumaYaw -= turnSpeed;
            targetRoll = 22.0f;
        }

        pumaRoll = glm::mix(pumaRoll, targetRoll, glm::clamp(deltaTime * 8.0f, 0.0f, 1.0f));

        glm::vec3 forward(sin(glm::radians(pumaYaw)), 0.0f, cos(glm::radians(pumaYaw)));

        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) pumaPos += forward * moveSpeed;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) pumaPos -= forward * moveSpeed;
        if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS) pumaPos.y += moveSpeed;
        if (glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS) pumaPos.y -= moveSpeed;
    }
}

// ==============================================================================
// 4. CARGA COMPLETA DE GLTF (TODAS LAS MALLAS + TEXTURAS)
// ==============================================================================
struct PrimitiveMesh {
    GLuint VAO = 0, VBO = 0, normVBO = 0, uvVBO = 0, EBO = 0;
    GLsizei indexCount = 0;
    GLenum indexType = GL_UNSIGNED_SHORT;
    GLuint textureID = 0;
    bool hasTexture = false;
    size_t indexByteOffset = 0;
};

std::vector<PrimitiveMesh> gltfPrimitives;

bool loadGLTFModel(const std::string& path) {
    gltfPrimitives.clear();
    tinygltf::Model model; tinygltf::TinyGLTF loader; std::string err, warn;
    bool ok = (path.find(".gltf") != std::string::npos)
        ? loader.LoadASCIIFromFile(&model, &err, &warn, path)
        : loader.LoadBinaryFromFile(&model, &err, &warn, path);

    if (!ok) {
        std::cerr << "Error cargando GLTF (" << path << "): " << err << std::endl;
        return false;
    }

    std::vector<GLuint> loadedTextures(model.textures.size(), 0);
    for (size_t i = 0; i < model.textures.size(); ++i) {
        int imgIdx = model.textures[i].source;
        if (imgIdx >= 0 && imgIdx < static_cast<int>(model.images.size())) {
            const tinygltf::Image& img = model.images[imgIdx];
            GLuint texID;
            glGenTextures(1, &texID);
            glBindTexture(GL_TEXTURE_2D, texID);
            GLenum format = (img.component == 4) ? GL_RGBA : GL_RGB;
            glTexImage2D(GL_TEXTURE_2D, 0, format, img.width, img.height, 0, format, GL_UNSIGNED_BYTE, img.image.data());
            glGenerateMipmap(GL_TEXTURE_2D);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            loadedTextures[i] = texID;
        }
    }

    for (const auto& mesh : model.meshes) {
        for (const auto& primitive : mesh.primitives) {
            if (primitive.attributes.find("POSITION") == primitive.attributes.end()) continue;

            PrimitiveMesh pm;
            glGenVertexArrays(1, &pm.VAO);
            glBindVertexArray(pm.VAO);

            const auto& posAcc = model.accessors[primitive.attributes.at("POSITION")];
            const auto& posView = model.bufferViews[posAcc.bufferView];
            size_t posStride = posAcc.ByteStride(posView) ? posAcc.ByteStride(posView) : sizeof(float) * 3;
            glGenBuffers(1, &pm.VBO); glBindBuffer(GL_ARRAY_BUFFER, pm.VBO);
            glBufferData(GL_ARRAY_BUFFER, posView.byteLength, &model.buffers[posView.buffer].data[posView.byteOffset], GL_STATIC_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(posStride), (void*)posAcc.byteOffset);

            if (primitive.attributes.find("NORMAL") != primitive.attributes.end()) {
                const auto& normAcc = model.accessors[primitive.attributes.at("NORMAL")];
                const auto& normView = model.bufferViews[normAcc.bufferView];
                size_t normStride = normAcc.ByteStride(normView) ? normAcc.ByteStride(normView) : sizeof(float) * 3;
                glGenBuffers(1, &pm.normVBO); glBindBuffer(GL_ARRAY_BUFFER, pm.normVBO);
                glBufferData(GL_ARRAY_BUFFER, normView.byteLength, &model.buffers[normView.buffer].data[normView.byteOffset], GL_STATIC_DRAW);
                glEnableVertexAttribArray(1);
                glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(normStride), (void*)normAcc.byteOffset);
            }

            if (primitive.attributes.find("TEXCOORD_0") != primitive.attributes.end()) {
                const auto& uvAcc = model.accessors[primitive.attributes.at("TEXCOORD_0")];
                const auto& uvView = model.bufferViews[uvAcc.bufferView];
                size_t uvStride = uvAcc.ByteStride(uvView) ? uvAcc.ByteStride(uvView) : sizeof(float) * 2;
                glGenBuffers(1, &pm.uvVBO); glBindBuffer(GL_ARRAY_BUFFER, pm.uvVBO);
                glBufferData(GL_ARRAY_BUFFER, uvView.byteLength, &model.buffers[uvView.buffer].data[uvView.byteOffset], GL_STATIC_DRAW);
                glEnableVertexAttribArray(2);
                glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(uvStride), (void*)uvAcc.byteOffset);
            }

            if (primitive.material >= 0 && primitive.material < static_cast<int>(model.materials.size())) {
                int texIdx = model.materials[primitive.material].pbrMetallicRoughness.baseColorTexture.index;
                if (texIdx >= 0 && texIdx < static_cast<int>(loadedTextures.size()) && loadedTextures[texIdx] != 0) {
                    pm.textureID = loadedTextures[texIdx];
                    pm.hasTexture = true;
                }
            }

            const auto& indAcc = model.accessors[primitive.indices];
            const auto& indView = model.bufferViews[indAcc.bufferView];
            pm.indexCount = static_cast<GLsizei>(indAcc.count);
            pm.indexType = indAcc.componentType;
            pm.indexByteOffset = indAcc.byteOffset;
            glGenBuffers(1, &pm.EBO); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, pm.EBO);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, indView.byteLength, &model.buffers[indView.buffer].data[indView.byteOffset], GL_STATIC_DRAW);

            glBindVertexArray(0);
            gltfPrimitives.push_back(pm);
        }
    }
    return !gltfPrimitives.empty();
}

GLuint loadCubemap(const std::vector<std::string>& faces) {
    GLuint textureID;
    glGenTextures(1, &textureID);
    glBindTexture(GL_TEXTURE_CUBE_MAP, textureID);

    int width, height, nrChannels;
    for (unsigned int i = 0; i < faces.size(); i++) {
        unsigned char* data = stbi_load(faces[i].c_str(), &width, &height, &nrChannels, 3);
        if (data) {
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE, data);
            stbi_image_free(data);
        }
        else {
            std::cerr << "No se pudo cargar cara Skybox: " << faces[i] << std::endl;
        }
    }
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    return textureID;
}

GLuint compileShader(const char* vShader, const char* fShader) {
    GLuint vs = glCreateShader(GL_VERTEX_SHADER); glShaderSource(vs, 1, &vShader, NULL); glCompileShader(vs);
    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER); glShaderSource(fs, 1, &fShader, NULL); glCompileShader(fs);
    GLuint prog = glCreateProgram(); glAttachShader(prog, vs); glAttachShader(prog, fs); glLinkProgram(prog);
    glDeleteShader(vs); glDeleteShader(fs); return prog;
}

// ==============================================================================
// MAIN
// ==============================================================================
int main() {
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(1280, 720, "Proyecto Final - Bosque 360, Puma 3ra Persona, GLTF & Phong", NULL, NULL);
    glfwMakeContextCurrent(window);
    glfwSetCursorPosCallback(window, mouse_callback);
    glfwSetScrollCallback(window, scroll_callback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    gladLoadGLLoader((GLADloadproc)glfwGetProcAddress);
    glEnable(GL_DEPTH_TEST);

    GLuint litShader = compileShader(litVertexShader, litFragmentShader);
    GLuint skyShader = compileShader(skyboxVertexShader, skyboxFragmentShader);
    GLuint unlitShader = compileShader(unlitVertexShader, unlitFragmentShader);

    // 1. Curva Bézier
    std::vector<glm::vec3> bezierPoints;
    for (int i = 0; i <= 100; ++i) bezierPoints.push_back(calcularBezier(i / 100.0f));
    GLuint curveVAO, curveVBO; glGenVertexArrays(1, &curveVAO); glGenBuffers(1, &curveVBO);
    glBindVertexArray(curveVAO); glBindBuffer(GL_ARRAY_BUFFER, curveVBO);
    glBufferData(GL_ARRAY_BUFFER, bezierPoints.size() * sizeof(glm::vec3), bezierPoints.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, (void*)0);

    // 2. Skybox 360° en formato .PNG
    float skyboxVertices[] = {
        -1, 1,-1, -1,-1,-1,  1,-1,-1,  1,-1,-1,  1, 1,-1, -1, 1,-1,
        -1,-1, 1, -1,-1,-1, -1, 1,-1, -1, 1,-1, -1, 1, 1, -1,-1, 1,
         1,-1,-1,  1,-1, 1,  1, 1, 1,  1, 1, 1,  1, 1,-1,  1,-1,-1,
        -1,-1, 1, -1, 1, 1,  1, 1, 1,  1, 1, 1,  1,-1, 1, -1,-1, 1,
        -1, 1,-1,  1, 1,-1,  1, 1, 1,  1, 1, 1, -1, 1, 1, -1, 1,-1,
        -1,-1,-1, -1,-1, 1,  1,-1,-1,  1,-1,-1, -1,-1, 1,  1,-1, 1
    };
    GLuint skyVAO, skyVBO; glGenVertexArrays(1, &skyVAO); glGenBuffers(1, &skyVBO);
    glBindVertexArray(skyVAO); glBindBuffer(GL_ARRAY_BUFFER, skyVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(skyboxVertices), skyboxVertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);

    GLuint cubemapTexture = loadCubemap({
        "Skybox/px.png", "Skybox/nx.png", "Skybox/py.png",
        "Skybox/ny.png", "Skybox/pz.png", "Skybox/nz.png"
        });

    // 3. Carga de tu modelo GLB
    loadGLTFModel("Model/Puma.glb");

    while (!glfwWindowShouldClose(window)) {
        float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window);

        if (modoBezierAuto) {
            float t = (sin(currentFrame * 0.45f) + 1.0f) / 2.0f;
            float dirSign = cos(currentFrame * 0.45f) >= 0.0f ? 1.0f : -1.0f;
            pumaPos = calcularBezier(t);
            glm::vec3 tangent = calcularTangenteBezier(t) * dirSign;
            pumaYaw = glm::degrees(atan2(tangent.x, tangent.z));
            pumaRoll = sin(currentFrame * 0.9f) * 18.0f;
        }

        // Cámara orbital en 3RA PERSONA con mayor distancia (camDistance)
        float horizDist = camDistance * cos(glm::radians(camPitch));
        float vertDist = camDistance * sin(glm::radians(camPitch));
        float totalAngle = pumaYaw + camYaw;

        glm::vec3 cameraPos;
        cameraPos.x = pumaPos.x - horizDist * sin(glm::radians(totalAngle));
        cameraPos.y = pumaPos.y + vertDist + 1.5f;
        cameraPos.z = pumaPos.z - horizDist * cos(glm::radians(totalAngle));

        glm::vec3 targetLookAt = pumaPos + glm::vec3(0.0f, 0.9f, 0.0f);
        glm::mat4 view = glm::lookAt(cameraPos, targetLookAt, glm::vec3(0.0f, 1.0f, 0.0f));
        glm::mat4 projection = glm::perspective(glm::radians(45.0f), 1280.0f / 720.0f, 0.1f, 150.0f);

        glClearColor(0.2f, 0.25f, 0.2f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // --- RENDER 1: PERSONAJE PRINCIPAL (PUMA) ---
        glUseProgram(litShader);
        glm::vec3 lightPos = pumaPos + glm::vec3(2.0f, 8.0f, 3.0f);
        glUniformMatrix4fv(glGetUniformLocation(litShader, "view"), 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(glGetUniformLocation(litShader, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
        glUniform3fv(glGetUniformLocation(litShader, "lightPos"), 1, glm::value_ptr(lightPos));
        glUniform3fv(glGetUniformLocation(litShader, "viewPos"), 1, glm::value_ptr(cameraPos));
        glUniform3f(glGetUniformLocation(litShader, "lightColor"), 1.0f, 0.96f, 0.88f);
        glUniform3f(glGetUniformLocation(litShader, "objectColor"), 0.82f, 0.62f, 0.38f);

        glm::mat4 modelMatrix = glm::mat4(1.0f);
        modelMatrix = glm::translate(modelMatrix, pumaPos);
        modelMatrix = glm::rotate(modelMatrix, glm::radians(pumaYaw + pumaSpin), glm::vec3(0.0f, 1.0f, 0.0f));
        modelMatrix = glm::rotate(modelMatrix, glm::radians(pumaRoll), glm::vec3(0.0f, 0.0f, 1.0f));
        modelMatrix = glm::scale(modelMatrix, glm::vec3(1.2f)); // Escala un poco más compacta
        glUniformMatrix4fv(glGetUniformLocation(litShader, "model"), 1, GL_FALSE, glm::value_ptr(modelMatrix));

        for (const auto& pm : gltfPrimitives) {
            glUniform1i(glGetUniformLocation(litShader, "hasTexture"), pm.hasTexture ? 1 : 0);
            if (pm.hasTexture) {
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, pm.textureID);
                glUniform1i(glGetUniformLocation(litShader, "diffuseMap"), 0);
            }
            glBindVertexArray(pm.VAO);
            glDrawElements(GL_TRIANGLES, pm.indexCount, pm.indexType, (void*)pm.indexByteOffset);
        }

        // --- RENDER 2: LÍNEA BÉZIER ---
        glUseProgram(unlitShader);
        glUniformMatrix4fv(glGetUniformLocation(unlitShader, "view"), 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(glGetUniformLocation(unlitShader, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
        glUniformMatrix4fv(glGetUniformLocation(unlitShader, "model"), 1, GL_FALSE, glm::value_ptr(glm::mat4(1.0f)));
        glUniform3f(glGetUniformLocation(unlitShader, "color"), 1.0f, 0.85f, 0.15f);
        glBindVertexArray(curveVAO); glLineWidth(2.5f); glDrawArrays(GL_LINE_STRIP, 0, static_cast<GLsizei>(bezierPoints.size()));

        // --- RENDER 3: SKYBOX 360° (.PNG) ---
        glDepthFunc(GL_LEQUAL);
        glUseProgram(skyShader);
        glm::mat4 skyView = glm::mat4(glm::mat3(view));
        glUniformMatrix4fv(glGetUniformLocation(skyShader, "view"), 1, GL_FALSE, glm::value_ptr(skyView));
        glUniformMatrix4fv(glGetUniformLocation(skyShader, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
        glBindVertexArray(skyVAO);
        glBindTexture(GL_TEXTURE_CUBE_MAP, cubemapTexture);
        glDrawArrays(GL_TRIANGLES, 0, 36);
        glDepthFunc(GL_LESS);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }
    glfwTerminate();
    return 0;
}