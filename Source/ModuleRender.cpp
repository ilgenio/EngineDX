#include "Globals.h"

#include "ModuleRender.h"

#include "Application.h"
#include "ModuleD3D12.h"
#include "ModuleScene.h"
#include "ModuleCamera.h"
#include "ModuleShaderDescriptors.h"
#include "ModuleRingBuffer.h"

#include "Scene.h"
#include "Model.h"
#include "Skybox.h"
#include "Light.h"

#include "DebugDrawPass.h"
#include "ImGuiPass.h"
#include "RenderMeshPass.h"
#include "GBufferExportPass.h"
#include "DeferredPass.h"
#include "RenderTexture.h"
#include "SkinningPass.h"
#include "BuildTileLightsPass.h"
#include "ShadowMapPass.h"
#include "DecalPass.h"
#include "DepthMinMaxPass.h"
#include "SSAOPass.h"
#include "TAAPass.h"
#include "Mesh.h"

#include "json_utils.h"

#define SUN_DISTANCE 100.0f

#define USE_DEPTH_MIN_MAX_PASS 1


ModuleRender::ModuleRender()
{

}

ModuleRender::~ModuleRender()
{

}

bool ModuleRender::init()
{
    ModuleD3D12* d3d12 = app->getD3D12();

    debugDesc           = app->getShaderDescriptors()->allocTable();

    debugDrawPass        = std::make_unique<DebugDrawPass>(d3d12->getDevice(), d3d12->getDrawCommandQueue(), false, debugDesc.getCPUHandle(0), debugDesc.getGPUHandle(0));
    imguiPass            = std::make_unique<ImGuiPass>(d3d12->getDevice(), d3d12->getHWnd(), debugDesc.getCPUHandle(1), debugDesc.getGPUHandle(1));
    renderTexture        = std::make_unique<RenderTexture>("MainOutput", DXGI_FORMAT_R8G8B8A8_UNORM, Vector4(0.188f, 0.208f, 0.259f, 1.0f), DXGI_FORMAT_UNKNOWN, 1.0f, false, false);
    renderMeshPass       = std::make_unique<RenderMeshPass>();
    gbufferPass          = std::make_unique<GBufferExportPass>();
    deferredPass         = std::make_unique<DeferredPass>();
    skinningPass         = std::make_unique<SkinningPass>();
    buildTileLightsPass  = std::make_unique<BuildTileLightsPass>();
    decalPass            = std::make_unique<DecalPass>();  
    shadowMapPass        = std::make_unique<ShadowMapPass>();
    depthMinMaxPass      = std::make_unique<DepthMinMaxPass>();
    ssaoPass             = std::make_unique<SSAOPass>();
    taaPass              = std::make_unique<TAAPass>();

    bool ok = renderMeshPass->init(false);
    ok = ok && gbufferPass->init();
    ok = ok && deferredPass->init();

    return ok;

}

bool ModuleRender::cleanUp()
{
    imguiPass.reset();
    debugDrawPass.reset();

    return true;
}

void ModuleRender::updateShadowFrustum() 
{
    const auto& directionalLights = app->getScene()->getScene()->getDirectionalLights();
    if (!directionalLights.empty())
    {
        float aspect = getRenderTargetAspect();

        // Compute real near and far planes distances to the scene to get a tighter bounding sphere. 
        // This is needed to avoid shadow quality issues when the near/far planes are too far apart.
        ModuleCamera* camera = app->getCamera();
        const Matrix& view = camera->getView();

        float currentNear = camera->getNearPlane();
        float currentFar = camera->getFarPlane();

        float minDistance = FLT_MAX;
        float maxDistance = 0.0f;

        for(const auto& renderMesh : renderList)
        {
            const BoundingSphere& bsphere = renderMesh.mesh->getBoundingSphere();
            BoundingSphere transformedSphere;

            bsphere.Transform(transformedSphere, renderMesh.transform * view );
            
            minDistance = std::min(minDistance, -transformedSphere.Center.z - transformedSphere.Radius);
            maxDistance = std::max(maxDistance, -transformedSphere.Center.z + transformedSphere.Radius);
        }

        // Adjust the near and far planes based on the computed distances

        if (minDistance > maxDistance)
        {
            minDistance = currentNear;
            maxDistance = currentFar;
        }
        else
        {
            minDistance = std::max(currentNear, minDistance);
            maxDistance = std::min(maxDistance, currentFar);
            maxDistance = std::max(maxDistance, minDistance + 0.0001f);
        }

        Matrix proj = Matrix::CreatePerspectiveFieldOfView(camera->getFov(), aspect, minDistance, maxDistance);
            
        BoundingFrustum frustum;
        frustum.CreateFromMatrix(frustum, proj, true);
        frustum.Origin = camera->getPos();
        frustum.Orientation = camera->getRot();

        BoundingSphere shadowSphere;
        BoundingSphere::CreateFromFrustum(shadowSphere, frustum);

        // Compute Shadow casters
        const Vector3& lightDir = directionalLights[0]->Ld;

        // Orthographic projection
        shadowProj = Matrix::CreateOrthographic(shadowSphere.Radius * 2.0f, shadowSphere.Radius * 2.0f, 0.0f, shadowSphere.Radius * 2.0f + SUN_DISTANCE);

        // View
        Vector3 eye = shadowSphere.Center - lightDir * (shadowSphere.Radius + SUN_DISTANCE);
        Vector3 target = shadowSphere.Center;
        Vector3 up = Vector3::Up;
        shadowView = Matrix::CreateLookAt(eye, target, up);

        // Get Planes for doing culling
        Vector4 shadowFrustumPlanes[6];
        getPlanes(shadowFrustumPlanes, shadowView * shadowProj, true);

        // Frustum Culling
        shadowCasters.clear();
        app->getScene()->getScene()->frustumCulling(shadowFrustumPlanes, shadowCasters);
    }
}


void ModuleRender::preRender()
{
    // Frustum culling
    if (renderTexture->isValid())
    {
        float aspect = float(renderTexture->getWidth()) / float(renderTexture->getHeight());

        Vector4 planes[6];
        ModuleCamera* camera = app->getCamera();
        camera->getFrustumPlanes(planes, aspect, false);

        renderList.clear();
        Scene* scene = app->getScene()->getScene();
        scene->frustumCulling(planes, renderList);

        updateShadowFrustum();
    }

    // ImGui and DebugDraw commands

    imguiPass->startFrame();

    ImGuiID dockspace_id = ImGui::GetID("MyDockNodeId");
    ImGui::DockSpaceOverViewport(dockspace_id);

    static bool init = true;
    if (init)
    {
        init = false;
        ImVec2 mainSize = ImGui::GetMainViewport()->Size;

        ImGui::DockBuilderRemoveNode(dockspace_id);
        ImGui::DockBuilderAddNode(dockspace_id, ImGuiDockNodeFlags_CentralNode);
        ImGui::DockBuilderSetNodeSize(dockspace_id, mainSize);

        ImGuiID dock_id_left = 0, dock_id_center = 0, dock_id_right = 0;
        ImGui::DockBuilderSplitNode(dockspace_id, ImGuiDir_Left, 0.2f, &dock_id_left, &dockspace_id);
        ImGui::DockBuilderSplitNode(dockspace_id, ImGuiDir_Right, 0.25f, &dock_id_right, &dock_id_center);
        ImGui::DockBuilderDockWindow("Viewer Properties", dock_id_right);
        ImGui::DockBuilderDockWindow("Scene", dock_id_center);
        ImGui::DockBuilderDockWindow("Objects", dock_id_left);

        ImGui::DockBuilderFinish(dockspace_id);
    }

    if (canvasSize.x > 0.0f && canvasSize.y > 0.0f)
    {
        UINT sizeX = UINT(canvasSize.x);
        UINT sizeY = UINT(canvasSize.y);
        renderTexture->resize(sizeX, sizeY);
        renderData.gBuffer.resize(sizeX, sizeY);
        buildTileLightsPass->resize(sizeX, sizeY);
        depthMinMaxPass->resize(sizeX, sizeY);
        ssaoPass->resize(sizeX, sizeY);
        taaPass->resize(sizeX, sizeY);
    }

    ModuleD3D12* d3d12 = app->getD3D12();
    unsigned width = d3d12->getWindowWidth();
    unsigned height = d3d12->getWindowHeight();

    ModuleScene* scene = app->getScene();

    if (scene && scene->getModelCount() > 0)
    {
        imGuiDrawCommands();
    }
}

void ModuleRender::imGuiDrawCommands()
{
    ImGui::Begin("Viewer Properties");
    ImGui::Separator();
    ImGui::Text("FPS: [%d]. Avg. elapsed (Ms): [%g] ", uint32_t(app->getFPS()), app->getAvgElapsedMs());
    ImGui::Separator();
    ModuleCamera* camera = app->getCamera();
    ImGui::Text("Camera pos: [%.2f, %.2f, %.2f], Camera spherical angles: [%.2f, %.2f]", camera->getPos().x, camera->getPos().y, camera->getPos().z, XMConvertToDegrees(camera->getPolar()), XMConvertToDegrees(camera->getAzimuthal()));

    ImGui::Separator();

    ImGui::Text("Rendering %d meshes with %d lights", renderList.size(), app->getScene()->getLightCount());    

    ImGui::Separator();

    ImGui::End();

    bool viewerFocused = false;
    ImGui::Begin("Scene");
    const char* frameName = "Scene Frame";
    ImGuiID id(10);

    ImVec2 max = ImGui::GetWindowContentRegionMax();
    ImVec2 min = ImGui::GetWindowContentRegionMin();
    canvasPos = min;
    canvasSize = ImVec2(max.x - min.x, max.y - min.y);
    ImVec2 cursorPos = ImGui::GetCursorScreenPos();

    ImGui::BeginChildFrame(id, canvasSize, ImGuiWindowFlags_NoScrollbar);
    viewerFocused = ImGui::IsWindowFocused();

    if (renderTexture->isValid())
    {
        if (applyTAA)
        {
            ImGui::Image((ImTextureID)taaPass->getSrvHandle().ptr, canvasSize);
        }
        else
        {
            ImGui::Image((ImTextureID)renderTexture->getSrvHandle().ptr, canvasSize);
        }
    }

    if (showGuizmo)
    {
        ImGuizmo::BeginFrame();

        if (ImGui::IsKeyPressed(ImGuiKey_T)) gizmoOperation = ImGuizmo::TRANSLATE;
        if (ImGui::IsKeyPressed(ImGuiKey_R)) gizmoOperation = ImGuizmo::ROTATE;

        const Matrix& viewMatrix = camera->getView();
        Matrix projMatrix = camera->getPerspectiveProj(float(canvasSize.x) / float(canvasSize.y));

        ImGuizmo::SetRect(cursorPos.x, cursorPos.y, canvasSize.x, canvasSize.y);
        ImGuizmo::SetDrawlist();
        ImGuizmo::Manipulate((const float*)&viewMatrix, (const float*)&projMatrix, gizmoOperation, ImGuizmo::LOCAL, (float*)&guizmoTransform);
    }

    ImGui::EndChildFrame();
    ImGui::End();

    camera->setEnableInput(viewerFocused && !ImGuizmo::IsUsing());
}

void ModuleRender::updatePerFrameData()
{
    ModuleCamera* camera = app->getCamera();
    Scene* scene = app->getScene()->getScene();

    int width = renderTexture->getWidth();
    int height = renderTexture->getHeight();

    float aspect = float(width) / float(height);
    const Matrix& invView = camera->getCamera(); // Note: camera matrix is the inverse of the view matrix
    const Matrix& view = camera->getView();
    Matrix projNoJitter = camera->getPerspectiveProj(aspect);
    Matrix proj = projNoJitter;

    if (applyTAA)
    {
        // Apply jitter to the projection matrix for TAA
        Vector2 halton = halton23(frameIndex++) - Vector2(0.5f, 0.5f);
        //LOG("halton: [%f, %f]", halton.x, halton.y);
        Vector2 jitter = halton * Vector2(2.0f / width, 2.0f / height);  // Note: NDC space is [-1, 1], so we need to scale by 2.0f

        proj.m[2][0] = jitter.x;
        proj.m[2][1] = jitter.y;
    }

    renderData.prevViewProjNoJitter = renderData.viewProjNoJitter;
    renderData.prevWidth = renderData.width;
    renderData.prevHeight = renderData.height;

    renderData.view = view;
    renderData.proj = proj;
    renderData.invView = invView;
    renderData.viewProj = view * proj;
    renderData.viewProjNoJitter = view * projNoJitter;
    renderData.width = width;
    renderData.height = height;

    PerFrame perFrameData = {};
    perFrameData.numDirectionalLights = UINT(scene->getDirectionalLights().size());
    perFrameData.numPointLights = UINT(scene->getPointLights().size());
    perFrameData.numSpotLights = UINT(scene->getSpotLights().size());
    perFrameData.numRoughnessLevels = app->getScene()->getSkybox()->getNumIBLMipLevels();
    perFrameData.width = width;
    perFrameData.height = height;
    perFrameData.cameraPosition = camera->getPos();
    perFrameData.proj = proj.Transpose();
    perFrameData.invView = invView.Transpose();

    renderData.perFrameBuffer = app->getRingBuffer()->alloc(&perFrameData);
    renderData.iblTable = app->getScene()->getSkybox()->getIBLTable();
    renderData.shadowMapMoments = shadowMapPass->getMomentsSRV();
    renderData.ssaoResult = ssaoPass->getSSAOSRV();
}

void ModuleRender::renderGBuffer(ID3D12GraphicsCommandList* commandList)
{
    // Render GBuffer passes and transitions 
    renderData.gBuffer.beginRender(commandList);
    gbufferPass->render(commandList, renderList, renderData);

    // Transition depth buffer to SRV for light culling and decals rendering
    renderData.gBuffer.transitionDepthToSRV(commandList);

    // Render decals
    decalPass->render(commandList, app->getScene()->getDecals(), renderData);
    renderData.gBuffer.endRender(commandList);
}

void ModuleRender::updateLightsList(ID3D12GraphicsCommandList* commandList)
{
    Scene* scene = app->getScene()->getScene();

    // TODO: Crash if no lights
    buildTileLightsPass->record(commandList, renderData.width, renderData.height, renderData.view, renderData.proj, scene->getPointLights(), scene->getSpotLights(),
        renderData.gBuffer.getSrvTableDesc().getGPUHandle(GBuffer::BUFFER_DEPTH));

    ModuleRingBuffer* ringBuffer = app->getRingBuffer();

    auto buildData = [=]<typename T>(std::span<T*> list) -> D3D12_GPU_VIRTUAL_ADDRESS
    {
        std::vector<T> data;
        data.reserve(list.size());

        for (T* light : list)
        {
            data.push_back(*light);
        }

        return ringBuffer->alloc(data.data(), data.size());
    };

    renderData.lightsData.directionalLightsAddress  = buildData(scene->getDirectionalLights());
    renderData.lightsData.pointLightsAddress        = buildData(scene->getPointLights());
    renderData.lightsData.spotLightsAddress         = buildData(scene->getSpotLights());
    renderData.lightsData.pointLightIndicesAddress  = buildTileLightsPass->getPointListAddress();
    renderData.lightsData.spotLightIndicesAddress   = buildTileLightsPass->getSpotListAddress();
}

void ModuleRender::renderToTexture(ID3D12GraphicsCommandList* commandList)
{
    BEGIN_EVENT(commandList, "Render Scene to Texture");

    renderData.gBuffer.transitionDepthToDSV(commandList);

    D3D12_CPU_DESCRIPTOR_HANDLE sharedDSV = renderData.gBuffer.getDsvDesc().getCPUHandle();
    renderTexture->beginRender(commandList, &sharedDSV);

    // Deferred pass
    deferredPass->render(commandList, renderData);

    // Render meshes forward TODO: In future will be the alpha blend pass
    //renderMeshPass->render(commandList, renderData);

    // Render the skybox
    app->getScene()->getSkybox()->render(commandList, renderData.proj);

    // Custom render scene functions (e.g. for demos)
    for (const auto& callback : renderCallbacks)
    {
        callback(commandList, renderData.view, renderData.proj);
    }

    // Debug Draw
    debugDrawPass->record(commandList, renderTexture->getWidth(), renderTexture->getHeight(), renderData.view, renderData.proj);

    // Transition to SRV
    renderTexture->endRender(commandList);

    END_EVENT(commandList);
}

void ModuleRender::render()
{
    ModuleD3D12* d3d12 = app->getD3D12();

    // gets command list and assigns descritpor heaps
    ID3D12GraphicsCommandList* commandList = d3d12->beginFrameRender();

    if (renderTexture->isValid() && canvasSize.x > 0.0f && canvasSize.y > 0.0f)
    {
        // Updates per-frame data
        updatePerFrameData();

        // Updates skinning
        skinningPass->render(commandList, std::span<RenderMesh>(renderList.data(), renderList.size()));

        // Depth reduction pass

        // G-Buffer export
        renderGBuffer(commandList);

        // Shadows
        const auto& directionalLights = app->getScene()->getScene()->getDirectionalLights();
        if (!directionalLights.empty())
        {
#if USE_DEPTH_MIN_MAX_PASS
            depthMinMaxPass->record(commandList, directionalLights[0]->Ld, renderData);
            renderData.shadowViewProjBuffer = depthMinMaxPass->getVPBufferAddress();
#else
            Matrix shadowViewProj = (shadowView * shadowProj).Transpose();
            renderData.shadowViewProjBuffer = app->getRingBuffer()->alloc(&shadowViewProj);
#endif

            shadowMapPass->render(commandList, shadowCasters, renderData);
        }

        // Tile light building pass
        updateLightsList(commandList);

        // SSAO Pass
        ssaoPass->render(commandList, renderData);

        // Do forward mesh rendering + deferred pass
        renderToTexture(commandList);

        // TAA Pass
        if (applyTAA)
        {
            taaPass->render(commandList, renderData, renderTexture->getSrvHandle());
        }
    }

    // Set backbuffer render target and transition to RT
    d3d12->setBackBufferRenderTarget(); 

    // ImGui rendering
    imguiPass->record(commandList);

    // Transition to Present, command list Close + queue 
    d3d12->endFrameRender();
}

void ModuleRender::executeCommands(ID3D12GraphicsCommandList* commandList) 
{
    if (SUCCEEDED(commandList->Close()))
    {
        ID3D12CommandList* commandLists[] = { commandList };
        app->getD3D12()->getDrawCommandQueue()->ExecuteCommandLists(1, commandLists);
    }
}

float ModuleRender::getRenderTargetAspect() const
{
    if (renderTexture->isValid())
    {
        return float(renderTexture->getWidth()) / float(renderTexture->getHeight());
    }

    return 0.0f;
}

std::span<RenderMesh> ModuleRender::getRenderList()
{
    return std::span<RenderMesh>(renderList.data(), renderList.size());
}