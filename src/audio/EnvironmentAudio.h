#pragma once

// Local presentation only: no networking messages, no authority or gameplay changes.
#include "src/audio/AudioManager.h"
#include "src/audio/ServerRoomMix.h"
#include "src/animation/GlbAnimatedObjects.h"
#include "src/physics/PhysicsScene.h"
#include "src/rendering/ServerActivity.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>
#include <unordered_map>

namespace audio
{
    inline std::optional<server::Room> ServerRoomFromScene(const std::vector<SceneObject>& objects,
        const glb::AnimatedScene& doors)
    {
        const SceneObject *west=nullptr, *east=nullptr, *south=nullptr, *front=nullptr;
        for (const auto& o : objects) {
            if (o.id == "hirity_core_left_wall") west=&o;
            else if (o.id == "tabique_pasillo_laboratorio_s1_copy") east=&o;
            else if (o.id == "pared_sur_s3_copy") south=&o;
            else if (o.id == "hirity_core_front_wall") front=&o;
        }
        const auto door = std::find_if(doors.objetos.begin(),doors.objetos.end(),
            [](const auto& d){ return d.id == "hirity_core_server_door"; });
        if (!west || !east || !south || !front || door == doors.objetos.end()) return std::nullopt;
        return server::Room{west->position.x+std::abs(west->escala.y),
            east->position.x-std::abs(east->escala.y),
            south->position.y+std::abs(south->escala.y), front->position.y-std::abs(front->escala.y),
            door->position.x,door->position.y,front->position.z-std::abs(front->escala.z),
            front->position.z+std::abs(front->escala.z),true};
    }

    // EscapeUAB ceiling lamp hum v1: scene-authored light instances, even when no shader slot exists.
    inline std::vector<CeilingLampSource> CeilingLampSources(const std::vector<SceneObject>& objects)
    {
        std::vector<CeilingLampSource> sources;
        for (const auto& object : objects) {
            if (!object.luz.presente || !object.luz.encendida || object.id.empty()) continue;
            const glm::mat4 model = physics::ObjectMatrix(object);
            const glm::vec3 direction = glm::mat3(model) * glm::vec3(0.0f, -1.0f, 0.0f);
            const float length = glm::length(direction);
            // Same local lamp direction used by the shared renderer. Exclude upward/sideways lights.
            if (!std::isfinite(length) || length < 1e-5f || direction.z / length > -0.5f) continue;
            const glm::vec3 position(model * glm::vec4(object.luz.desplazamiento, 1.0f));
            if (std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z))
                sources.push_back({object.id, position});
        }
        return sources;
    }

    // One ambient source for the rack bank. Derive the acoustic room from the actual V4 walls.
    inline void UpdateServerAmbience(AudioManager& manager, const std::vector<SceneObject>& objects,
        const glb::AnimatedScene& doors, const glm::vec3& listener, float delta, bool active, float activeRunSeconds = 0.0f)
    {
        glm::vec3 source(0.0f);
        int count=0;
        if (active) for (const auto& o : objects) {
            if (rendering::server_activity::IsRack(o.id)) {
                source += o.position; ++count;
            }
        }
        const auto room = ServerRoomFromScene(objects, doors);
        if (!room || count != rendering::server_activity::RackCount) {
            manager.updateServerHum(glm::vec3(0.0f),0.0f,delta,false,activeRunSeconds); return;
        }
        const auto door = std::find_if(doors.objetos.begin(),doors.objetos.end(),
            [](const auto& d){ return d.id == "hirity_core_server_door"; });
        if (door == doors.objetos.end()) { manager.updateServerHum(glm::vec3(0.0f),0.0f,delta,false,activeRunSeconds); return; }
        // Opening/closing transitions use the smoothed volume, not a second sound instance.
        const bool open=door->estado==glb::DoorState::Open || door->estado==glb::DoorState::Opening;
        source /= static_cast<float>(count); source.z += 1.1f;
        manager.updateServerHum(source,server::Target(*room,listener.x,listener.y,listener.z,open),delta,active,activeRunSeconds);
    }

    // Observe the actual animation state (including host-replicated doors). No action
    // sounds for locked doors, initial snapshots, completed animations or paused frames.
    class DoorSoundTracker
    {
    public:
        template<class Emit>
        void Update(const glb::AnimatedScene& scene, bool active, Emit emit)
        {
            for (const auto& door : scene.objetos)
            {
                auto [it, inserted] = previous_.try_emplace(door.id, door.estado);
                if (!inserted && it->second != door.estado && active &&
                    (door.estado == glb::DoorState::Opening || door.estado == glb::DoorState::Closing))
                    emit(door);
                it->second = door.estado;
            }
            std::erase_if(previous_, [&](const auto& entry) {
                return std::none_of(scene.objetos.begin(), scene.objetos.end(),
                    [&](const auto& door) { return door.id == entry.first; });
            });
        }
    private:
        std::unordered_map<std::string, glb::DoorState> previous_;
    };

    class EnvironmentAudio
    {
    public:
        void Update(AudioManager& manager, const glb::AnimatedScene& doors, float delta,
            bool active, bool grounded, fps::StepState step, const glm::vec3& feet,
            std::string_view unlockedDoor = {}, unsigned int unlockPlayback = 0)
        {
            manager.setEnvironmentActive(active);
            const float distance = previousFeetValid_ && active
                ? glm::length(glm::vec2(feet - previousFeet_)) : 0.0f;
            previousFeet_ = feet;
            previousFeetValid_ = active;
            // Do not turn a teleport or a respawn into a burst of footsteps.
            if (!active || step == fps::StepState::Idle || !grounded || !std::isfinite(distance) || distance > 1.0f)
                footsteps_.Reset();
            else if (footsteps_.Update(delta, distance, grounded, active, step))
                manager.playFootstep(step);
            doors_.Update(doors, active, [&](const glb::AnimatedObject& door) {
                const glm::vec3 point = glb::InteractionPoint(door);
                const bool opening = door.estado == glb::DoorState::Opening;
                const auto precedingCue = opening && door.id == unlockedDoor ? unlockPlayback : 0;
                manager.playDoorSound(opening, point.x, point.y, point.z, precedingCue);
            });
        }
        void Suspend(AudioManager& manager)
        {
            manager.setEnvironmentActive(false);
            previousFeetValid_ = false;
            footsteps_.Reset();
        }
    private:
        fps::StepController footsteps_;
        DoorSoundTracker doors_;
        glm::vec3 previousFeet_{0.0f};
        bool previousFeetValid_ = false;
    };
}
