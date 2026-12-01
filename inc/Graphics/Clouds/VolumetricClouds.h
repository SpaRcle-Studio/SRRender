//
// Created by Monika on 06.10.2026.
//

#ifndef SR_ENGINE_GRAPHICS_VOLUMETRIC_CLOUDS_H
#define SR_ENGINE_GRAPHICS_VOLUMETRIC_CLOUDS_H

#include <Graphics/stdInclude.h>

#include <Utils/ECS/Component.h>
#include <Utils/Math/Vector2.h>
#include <Utils/Math/Vector3.h>
#include <Utils/Math/Vector4.h>

namespace SR_GTYPES_NS {
    class Shader;
}

namespace SR_GRAPH_NS {
    class RenderScene;

    /// Объемные облака. Рендерятся только при наличии активного компонента на сцене.
    /// Местная погода задается зонами (SetZone): внутри зоны покрытие, плотность и тип облаков плавно
    /// переходят к значениям зоны. Зоны не сохраняются - их выставляет логика игры.
    /// @displayName(Volumetric Clouds) @category(Render)
    class SR_GRAPHICS_DLL_API VolumetricClouds : public SR_UTILS_NS::Component {
        SR_CLASS()
        using Super = SR_UTILS_NS::Component;
        using RenderScenePtr = SR_HTYPES_NS::Ref<RenderScene>;
    public:
        /// Размер массивов CLOUDS_ZONE_* в шейдерах
        static constexpr uint32_t ZONES_MAX = 16;

    public:
        SR_NODISCARD bool ExecuteInEditMode() const override { return true; }
        SR_NODISCARD bool IsUpdatable() const noexcept override { return false; }

        void OnEnable() override;
        void OnDisable() override;
        void OnDestroy() override;

        void UseUniforms(SR_GTYPES_NS::Shader& shader) const;

        /// center - в процедурных координатах мира (worldProceduralPosition в шейдерах): на сферическом мире
        /// относительно центра WorldShape в осях сцены, на плоском - абсолютные, с учетом FloatingOrigin.
        /// softness - доля радиуса, на которой зона растворяется к краю. Зоны применяются по порядку
        /// индексов: следующая перекрывает предыдущую
        /// @method
        void SetZone(uint32_t index, const SR_MATH_NS::FVector3& center, float_t radius, float_t coverage, float_t densityScale, float_t cloudType, float_t softness);
        /// @method
        void SetZoneCount(uint32_t count);
        /// @method @evaluate
        SR_NODISCARD uint32_t GetZoneCount() const noexcept { return m_zoneCount; }
        /// @method @evaluate
        SR_NODISCARD uint32_t GetZoneCapacity() const noexcept { return ZONES_MAX; }

        SR_NODISCARD float_t GetOvercast() const noexcept { return m_overcast; }

    private:
        void RegisterClouds();
        void UnregisterClouds();

        SR_NODISCARD RenderScenePtr TryGetRenderScene() const;

    private:
        /// @property @group(Shape)
        float_t m_coverage = 0.45f;
        /// @property @group(Shape)
        float_t m_density = 0.04f;
        /// @property @group(Shape)
        float_t m_cloudType = 0.5f;
        /// @property @group(Shape)
        float_t m_shapeScale = 1.f;
        /// @property @group(Shape)
        float_t m_detailScale = 1.f;
        /// @property @group(Shape)
        float_t m_detailStrength = 0.35f;

        /// @property @group(Layer)
        float_t m_bottomHeight = 1500.f;
        /// @property @group(Layer)
        float_t m_thickness = 2500.f;
        /// @property @group(Layer)
        float_t m_maxDistance = 50000.f;

        /// @property @group(Wind)
        SR_MATH_NS::FVector2 m_windDirection = SR_MATH_NS::FVector2(1.f, 0.3f);
        /// @property @group(Wind)
        float_t m_windSpeed = 12.f;

        /// @property @group(Lighting)
        float_t m_lightAbsorption = 1.f;
        /// @property @group(Lighting)
        float_t m_ambientStrength = 1.f;
        /// @property @group(Lighting)
        float_t m_silverLining = 0.6f;
        /// @property @group(Lighting)
        float_t m_powderStrength = 0.6f;
        /// @property @group(Lighting) @drag(0.01f) @tooltip(Solid cloud cover above the observer, 0..1: dims direct light of the sun and the moon, softens shadows, hides stars and turns the ambient light gray)
        float_t m_overcast = 0.f;

        /// @property @group(Quality)
        uint32_t m_primarySteps = 48;
        /// @property @group(Quality)
        uint32_t m_lightSteps = 5;

        /// xyz - центр, w - радиус
        std::array<SR_MATH_NS::FVector4, ZONES_MAX> m_zones = {};
        /// покрытие, множитель плотности, тип облаков, мягкость края
        std::array<SR_MATH_NS::FVector4, ZONES_MAX> m_zoneShapes = {};
        uint32_t m_zoneCount = 0;

        bool m_isRegistered = false;
        mutable RenderScenePtr m_renderScene;

    };
}

#endif //SR_ENGINE_GRAPHICS_VOLUMETRIC_CLOUDS_H
