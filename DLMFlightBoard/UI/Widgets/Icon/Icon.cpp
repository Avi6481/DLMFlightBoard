#include "Common.hpp"
#include "Icon.h"

#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"

namespace UI::Widgets
{
    using D2D1::Matrix3x2F;

    static constexpr float GridSize = 24.f;
    static constexpr float StrokeWidth = 2.f;

    // Tessellated once per icon and size on the GPU; doing the curves again every frame was costly.
    struct IconMesh
    {
        ComPtr<ID2D1GeometryRealization> Stroke;
        ComPtr<ID2D1GeometryRealization> Fill;
    };

    static std::unordered_map<uint32_t, IconMesh> s_Meshes;
    static float s_MeshDpi = 0.f;

    void InitializeIcons()
    {
        if (!Icons::InitializeShapes())
            Log(L"icons could not be built");
    }

    void ReleaseIcons()
    {
        s_Meshes.clear();
        s_MeshDpi = 0.f;
    }

    static IconMesh* GetMesh(Icons::Icon icon, float size)
    {
        ID2D1DeviceContext1* context = Core::Context1();
        if (!context)
            return nullptr;

        if (s_MeshDpi != Core::g_Status.Dpi)
        {
            s_Meshes.clear();
            s_MeshDpi = Core::g_Status.Dpi;
        }

        const uint32_t key = (static_cast<uint32_t>(icon) << 16) | static_cast<uint32_t>(std::lround(size * 8.f));
        IconMesh& mesh = s_Meshes[key];
        if (!mesh.Stroke)
        {
            const float scale = size / GridSize;
            const D2D1_MATRIX_3X2_F place = Matrix3x2F::Translation(-GridSize / 2, -GridSize / 2) * Matrix3x2F::Scale(scale, scale);
            const float tolerance = D2D1::ComputeFlatteningTolerance(Matrix3x2F::Identity(), Core::g_Status.Dpi, Core::g_Status.Dpi, 1.f);

            ComPtr<ID2D1TransformedGeometry> stroke;
            if (SUCCEEDED(Core::Factory()->CreateTransformedGeometry(Icons::Stroke(icon), place, &stroke)))
                context->CreateStrokedGeometryRealization(stroke.Get(), tolerance, StrokeWidth * scale, Core::g_Strokes.Round.Get(), &mesh.Stroke);

            if (ID2D1PathGeometry* fillShape = Icons::Fill(icon))
            {
                ComPtr<ID2D1TransformedGeometry> fill;
                if (SUCCEEDED(Core::Factory()->CreateTransformedGeometry(fillShape, place, &fill)))
                    context->CreateFilledGeometryRealization(fill.Get(), tolerance, &mesh.Fill);
            }
        }

        return mesh.Stroke ? &mesh : nullptr;
    }

    void Icon(Icons::Icon icon, D2D1_POINT_2F center, float size, D2D1_COLOR_F color, float angleDeg)
    {
        ID2D1PathGeometry* shape = Icons::Stroke(icon);
        if (!shape || color.a <= 0.003f)
            return;

        if (IconMesh* mesh = GetMesh(icon, size))
        {
            Core::PushTransform(Matrix3x2F::Rotation(angleDeg) * Matrix3x2F::Translation(center.x, center.y));
            if (mesh->Fill)
                Core::Context1()->DrawGeometryRealization(mesh->Fill.Get(), Core::Brush(color));
            Core::Context1()->DrawGeometryRealization(mesh->Stroke.Get(), Core::Brush(color));
            Core::PopTransform();
            return;
        }

        // No geometry realizations on this driver: draw the paths directly.
        const float scale = size / GridSize;
        Core::PushTransform(Matrix3x2F::Translation(-GridSize / 2, -GridSize / 2) * Matrix3x2F::Rotation(angleDeg) * Matrix3x2F::Scale(scale, scale) *
                            Matrix3x2F::Translation(center.x, center.y));
        Core::PathFilled(Icons::Fill(icon), color);
        Core::Path(shape, color, StrokeWidth, Core::g_Strokes.Round.Get());
        Core::PopTransform();
    }
}
