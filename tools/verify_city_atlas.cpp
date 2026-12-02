#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <iostream>
int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        Assimp::Importer importer;
        const aiScene* scene = importer.ReadFile(argv[i], aiProcess_Triangulate | aiProcess_FlipUVs | aiProcess_CalcTangentSpace | aiProcess_GenSmoothNormals);
        if (!scene || !scene->HasMeshes()) { std::cerr << argv[i] << ": " << importer.GetErrorString() << '\n'; return 1; }
        size_t vertices = 0, faces = 0;
        for (unsigned j=0; j<scene->mNumMeshes; ++j) { vertices += scene->mMeshes[j]->mNumVertices; faces += scene->mMeshes[j]->mNumFaces; }
        std::cout << argv[i] << ": " << scene->mNumMeshes << " meshes, " << scene->mNumMaterials << " materials, " << vertices << " vertices, " << faces << " faces\n";
        for (unsigned j=0; j<scene->mNumMaterials; ++j) {
            aiString path;
            if (scene->mMaterials[j]->GetTexture(aiTextureType_BASE_COLOR, 0, &path) == AI_SUCCESS)
                std::cout << "  " << path.C_Str() << '\n';
        }
    }
}
