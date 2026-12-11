#include "Globals.h"

#include "Scene.h"
#include "Model.h"
#include "Light.h"
#include "QuadTree.h"
#include "Application.h"
#include "ModuleStaticBuffer.h"
#include "ModuleResources.h"

#define TINYGLTF_NO_STB_IMAGE_WRITE
#define TINYGLTF_NO_STB_IMAGE
#define TINYGLTF_NO_EXTERNAL_IMAGE 
#pragma warning(push)
#pragma warning(disable : 4018) 
#pragma warning(disable : 4267) 
#include "tiny_gltf.h"
#pragma warning(pop)

#include <algorithm>

Scene::Scene()
{
    quadTree = std::make_unique<QuadTree>();
    quadTree->init(8, 1024.0f, 96.0f);
}

Scene::~Scene()
{
    // Clean up models
    for (auto* model : models) {
        delete model;
    }
    models.clear();
    
    // Clean up lights
    for (auto* light : directionalLights) {
        delete light;
    }
    directionalLights.clear();
    
    for (auto* light : pointLights) {
        delete light;
    }
    pointLights.clear();
    
    for (auto* light : spotLights) {
        delete light;
    }
    spotLights.clear();
}

Model* Scene::loadModel(const char* fileName)
{
    tinygltf::TinyGLTF gltfContext;
    tinygltf::Model model;
    std::string error, warning;

    bool loadOk = gltfContext.LoadASCIIFromFile(&model, &error, &warning, fileName);
    if (loadOk)
    {
        Model* newModel = new Model(this, fileName);

        if(newModel->load(model))
        {
            models.push_back(newModel);

            app->getStaticBuffer()->uploadData();

            return newModel;
        }
        else
        {
            delete newModel;
            LOG("Failed to load model data.");
        }
    }

    LOG("Error loading %s: %s", fileName, error.c_str());

    return nullptr;
}

void Scene::onRemoveModel(Model *model)
{
    std::erase(models, model);
}

Light* Scene::addLight(const Directional &directional)
{
    Directional* dir = new Directional(directional);
    directionalLights.push_back(dir);

    return new Light(dir, this);
}

Light* Scene::addLight(const Point &point)
{
    Point* pt = new Point(point);
    pointLights.push_back(pt);

    return new Light(pt, this);   
}

Light* Scene::addLight(const Spot &spot)
{
    Spot* sp = new Spot(spot);
    spotLights.push_back(sp);

    return new Light(sp, this);
}

void Scene::onRemoveLight(Light *light)
{

    switch (light->type)
    {
        case LIGHT_DIRECTIONAL:
            std::erase(directionalLights, light->data.directional);
        break;
        case LIGHT_POINT:
            std::erase(pointLights, light->data.point);
            break;
        case LIGHT_SPOT:
            std::erase(spotLights, light->data.spot);
            break;
    }
}

void Scene::updateAnimations(float deltaTime)
{
    for (Model* model : models)
    {
        model->updateAnim(deltaTime);
    }
}

void Scene::updateWorldTransforms()
{
    for(Model* model : models)
    {
        model->updateWorldTransforms();
        model->updateQuadTree(quadTree.get(), false);
    }
}

void Scene::frustumCulling(Vector4 planes[6], std::vector<RenderMesh>& renderList)
{
    Vector3 absPlanes[6];
    for (int i = 0; i < 6; ++i)
    {
        // Precompute absolute plane normals for faster box-frustum tests
        absPlanes[i] = Vector3(std::abs(planes[i].x), std::abs(planes[i].y), std::abs(planes[i].z));
    }

    // First cull quad tree
    std::vector<IntersectionType> containment;
    quadTree->frustumCulling(planes, absPlanes, containment);

    // Then cull models
    for(Model* model : models)
    {
        model->frustumCulling(planes, absPlanes, containment, renderList);
    }
}

void Scene::debugDrawQuadTree(const Vector4 planes[6], UINT level) const
{
    Vector3 absPlanes[6];
    for (int i = 0; i < 6; ++i)
    {
        // Precompute absolute plane normals for faster box-frustum tests
        absPlanes[i] = Vector3(std::abs(planes[i].x), std::abs(planes[i].y), std::abs(planes[i].z));
    }

    std::vector<IntersectionType> containment;
    quadTree->frustumCulling(planes, absPlanes, containment);
    quadTree->debugDraw(containment, level);
}

ComPtr<ID3D12Resource> Scene::loadTexture(const std::filesystem::path& path, bool defaultSRGB)
{
    auto it = textures.find(path);
    if (it != textures.end())
    {
        SharedTexture& shared = it->second;
        shared.count++;
        return shared.texture;
    }

    SharedTexture& shared = textures[path];
    shared.count = 1;
    shared.texture = app->getResources()->createTextureFromFile(path, defaultSRGB);

    return shared.texture;
}

void Scene::unloadTexture(const std::filesystem::path& path)
{
    auto it = textures.find(path);
    if (it != textures.end())
    {
        SharedTexture& shared = it->second;
        if (--shared.count == 0)
        {
            textures.erase(it);
        }
    } 
}