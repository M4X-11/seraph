
#include <iostream>
#include <vector>
#include <cmath>
#include <algorithm>
#include <string>

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyActivationListener.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>

using namespace JPH;

namespace Layers {
    static constexpr ObjectLayer NON_MOVING = 0;
    static constexpr ObjectLayer MOVING = 1;
};

class BPLayerInterfaceImpl final : public BroadPhaseLayerInterface {
public:
    uint GetNumBroadPhaseLayers() const override { return 2; }
    BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer inLayer) const override { return BroadPhaseLayer(inLayer); }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(BroadPhaseLayer inLayer) const override {
        return inLayer == BroadPhaseLayer(0) ? "NON_MOVING" : "MOVING";
    }
#endif
};

class ObjectVsBroadPhaseLayerFilterImpl : public ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(ObjectLayer inLayer1, BroadPhaseLayer inLayer2) const override {
        return inLayer1 == Layers::MOVING || inLayer2 == BroadPhaseLayer(Layers::MOVING);
    }
};

class ObjectLayerPairFilterImpl : public ObjectLayerPairFilter {
public:
    bool ShouldCollide(ObjectLayer inObject1, ObjectLayer inObject2) const override {
        return inObject1 == Layers::MOVING || inObject2 == Layers::MOVING;
    }
};

struct BatterySpec {
    std::string name;
    double nominal_voltage;
    double capacity_mah;
    double internal_res_ohm;
    double charge_coulombs = 0.0;

    void reset() { charge_coulombs = capacity_mah * 3.6; }
    double get_soc() const { return std::clamp(charge_coulombs / (capacity_mah * 3.6), 0.0, 1.0); }
    double get_ocv() const { return nominal_voltage * (0.85 + 0.27 * get_soc()); }
};

struct MotorSpec {
    std::string name;
    double stall_torque_nm;
    double no_load_rpm;
    double nominal_voltage;
    double resistance_ohm;

    double get_kt() const { return stall_torque_nm / (nominal_voltage / resistance_ohm); }
};

const char* kVertShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
uniform mat4 uModel;
uniform mat4 uViewProj;
out vec3 vNormal;
void main() {
    vNormal = mat3(transpose(inverse(uModel))) * aNormal;
    gl_Position = uViewProj * uModel * vec4(aPos, 1.0);
}
)";

const char* kFragShader = R"(
#version 330 core
in vec3 vNormal;
uniform vec3 uColor;
out vec4 FragColor;
void main() {
    vec3 lightDir = normalize(vec3(0.5, 1.0, 0.7));
    float diff = max(dot(normalize(vNormal), lightDir), 0.25);
    FragColor = vec4(uColor * diff, 1.0);
}
)";

struct Mesh {
    GLuint vao = 0, vbo = 0;
    int vertexCount = 0;
};

Mesh createBoxMesh(float hx, float hy, float hz) {
    float v[] = {
        -hx,-hy,-hz,  0, 0,-1,   hx,-hy,-hz,  0, 0,-1,   hx, hy,-hz,  0, 0,-1,
         hx, hy,-hz,  0, 0,-1,  -hx, hy,-hz,  0, 0,-1,  -hx,-hy,-hz,  0, 0,-1,
        -hx,-hy, hz,  0, 0, 1,   hx,-hy, hz,  0, 0, 1,   hx, hy, hz,  0, 0, 1,
         hx, hy, hz,  0, 0, 1,  -hx, hy, hz,  0, 0, 1,  -hx,-hy, hz,  0, 0, 1,
        -hx, hy, hz, -1, 0, 0,  -hx, hy,-hz, -1, 0, 0,  -hx,-hy,-hz, -1, 0, 0,
        -hx,-hy,-hz, -1, 0, 0,  -hx,-hy, hz, -1, 0, 0,  -hx, hy, hz, -1, 0, 0,
         hx, hy, hz,  1, 0, 0,   hx, hy,-hz,  1, 0, 0,   hx,-hy,-hz,  1, 0, 0,
         hx,-hy,-hz,  1, 0, 0,   hx,-hy, hz,  1, 0, 0,   hx, hy, hz,  1, 0, 0,
        -hx,-hy,-hz,  0,-1, 0,   hx,-hy,-hz,  0,-1, 0,   hx,-hy, hz,  0,-1, 0,
         hx,-hy, hz,  0,-1, 0,  -hx,-hy, hz,  0,-1, 0,  -hx,-hy,-hz,  0,-1, 0,
        -hx, hy,-hz,  0, 1, 0,   hx, hy,-hz,  0, 1, 0,   hx, hy, hz,  0, 1, 0,
         hx, hy, hz,  0, 1, 0,  -hx, hy, hz,  0, 1, 0,  -hx, hy,-hz,  0, 1, 0
    };
    Mesh m;
    m.vertexCount = 36;
    glGenVertexArrays(1, &m.vao);
    glGenBuffers(1, &m.vbo);
    glBindVertexArray(m.vao);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(v), v, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    return m;
}

Mesh createCylinderMesh(float radius, float halfHeight, int segs = 32) {
    std::vector<float> v;
    auto push = [&](glm::vec3 p, glm::vec3 n) {
        v.insert(v.end(), {p.x, p.y, p.z, n.x, n.y, n.z});
    };
    for (int i = 0; i < segs; ++i) {
        float a0 = (2.0f * float(M_PI) * i) / segs;
        float a1 = (2.0f * float(M_PI) * (i + 1)) / segs;
        float c0 = cos(a0), s0 = sin(a0), c1 = cos(a1), s1 = sin(a1);
        glm::vec3 p00(radius*c0, -halfHeight, radius*s0);
        glm::vec3 p10(radius*c1, -halfHeight, radius*s1);
        glm::vec3 p11(radius*c1,  halfHeight, radius*s1);
        glm::vec3 p01(radius*c0,  halfHeight, radius*s0);
        glm::vec3 n0(c0, 0, s0), n1(c1, 0, s1);

        push(p00, n0); push(p10, n1); push(p11, n1);
        push(p11, n1); push(p01, n0); push(p00, n0);
        push({0, halfHeight, 0}, {0,1,0}); push(p01, {0,1,0}); push(p11, {0,1,0});
        push({0,-halfHeight, 0}, {0,-1,0}); push(p10, {0,-1,0}); push(p00, {0,-1,0});
    }
    Mesh m;
    m.vertexCount = static_cast<int>(v.size() / 6);
    glGenVertexArrays(1, &m.vao);
    glGenBuffers(1, &m.vbo);
    glBindVertexArray(m.vao);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(float), v.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    return m;
}

glm::mat4 joltToGlm(RMat44Arg m) {
    glm::mat4 out(1.0f);
    for (int col = 0; col GetID(), EActivation::DontActivate);

    BodyCreationSettings wheel_settings(
        new CylinderShape(0.05f, 0.15f), RVec3(0.26, 0.0, 0.0),
        Quat::sRotation(Vec3::sAxisZ(), 0.5f * JPH_PI),
        EMotionType::Dynamic, Layers::MOVING
    );
    wheel_settings.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
    wheel_settings.mMassPropertiesOverride.mMass = 1.5f;
    wheel_settings.mAngularDamping = 0.08f;
    wheel_settings.mMaxAngularVelocity = 2000.0f;

    Body* wheel = body_interface.CreateBody(wheel_settings);
    body_interface.AddBody(wheel->GetID(), EActivation::Activate);

    HingeConstraintSettings hinge_settings;
    hinge_settings.mPoint1 = hinge_settings.mPoint2 = RVec3(0.2, 0.0, 0.0);
    hinge_settings.mHingeAxis1 = hinge_settings.mHingeAxis2 = Vec3::sAxisX();
    Ref<HingeConstraint> hinge = static_cast<HingeConstraint*>(hinge_settings.Create(*mount, *wheel));
    physics_system.AddConstraint(hinge);

    std::vector<BatterySpec> batteries = {
        {"3S 2200mAh LiPo (11.1V)", 11.1, 2200.0, 0.02},
        {"6S 5000mAh LiPo (22.2V)", 22.2, 5000.0, 0.015},
        {"9V Alkaline Block (9.0V)", 9.0, 550.0, 1.5}
    };
std::vector motors = {
{"775 Brushed DC (High Torque)", 0.78, 12000.0, 12.0, 0.15},
{"540 Hobby Motor (Standard)", 0.25, 18000.0, 7.4, 0.22},
{"NEMA-style Geared DC (Heavy)", 2.40, 3000.0, 24.0, 0.45}
};
int selBatt = 0, selMotor = 0;
batteries[selBatt].reset();
bool isPlaying = true;
float throttle = 0.5f;
float camYaw = 0.6f, camPitch = 0.35f, camDist = 1.2f;
double telemetryV = 0, telemetryI = 0, telemetryTau = 0, telemetryRpm = 0;
while (!glfwWindowShouldClose(window)) {
glfwPollEvents();
if (ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
ImVec2 d = ImGui::GetMouseDragDelta(ImGuiMouseButton_Right);
camYaw -= d.x * 0.01f;
camPitch = std::clamp(camPitch + d.y * 0.01f, -1.4f, 1.4f);
ImGui::ResetMouseDragDelta(ImGuiMouseButton_Right);
}
camDist = std::clamp(camDist - ImGui::GetIO().MouseWheel * 0.15f, 0.4f, 5.0f);
const double dt = 1.0 / 60.0;
if (isPlaying) {
auto& batt = batteries[selBatt];
const auto& mot = motors[selMotor];
double omega = std::abs(wheel->GetAngularVelocity().GetX());
telemetryRpm = omega * 60.0 / (2.0 * M_PI);
double kt = mot.get_kt();
double v_oc = batt.get_ocv() * throttle;
double back_emf = kt * omega;
double total_r = mot.resistance_ohm + batt.internal_res_ohm;
telemetryI = std::max(0.0, (v_oc - back_emf) / total_r);
telemetryV = v_oc - telemetryI * batt.internal_res_ohm;
telemetryTau = kt * telemetryI;
body_interface.ActivateBody(wheel->GetID());
wheel->AddTorque(Vec3(static_cast(telemetryTau), 0.0f, 0.0f));
batt.charge_coulombs = std::max(0.0, batt.charge_coulombs - telemetryI * dt);
physics_system.Update(static_cast(dt), 1, &temp_allocator, &job_system);
}
int w, h;
glfwGetFramebufferSize(window, &w, &h);
glViewport(0, 0, w, h);
glClearColor(0.12f, 0.14f, 0.17f, 1.0f);
glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
glm::vec3 camPos(
camDist * cos(camPitch) * sin(camYaw),
camDist * sin(camPitch),
camDist * cos(camPitch) * cos(camYaw)
);
glm::mat4 view = glm::lookAt(camPos, glm::vec3(0.1f, 0.0f, 0.0f), glm::vec3(0, 1, 0));
glm::mat4 proj = glm::perspective(glm::radians(45.0f), float(w) / std::max(1, h), 0.05f, 50.0f);
glm::mat4 viewProj = proj * view;
glUseProgram(prog);
glUniformMatrix4fv(glGetUniformLocation(prog, "uViewProj"), 1, GL_FALSE, glm::value_ptr(viewProj));
auto drawMesh = [&](const Mesh& m, const glm::mat4& model, glm::vec3 color) {
glUniformMatrix4fv(glGetUniformLocation(prog, "uModel"), 1, GL_FALSE, glm::value_ptr(model));
glUniform3fv(glGetUniformLocation(prog, "uColor"), 1, glm::value_ptr(color));
glBindVertexArray(m.vao);
glDrawArrays(GL_TRIANGLES, 0, m.vertexCount);
};
glm::mat4 mountMat = joltToGlm(body_interface.GetWorldTransform(mount->GetID()));
glm::mat4 wheelMat = joltToGlm(body_interface.GetWorldTransform(wheel->GetID()));
drawMesh(mountMesh, mountMat, {0.35f, 0.45f, 0.65f});
drawMesh(wheelMesh, wheelMat, {0.22f, 0.22f, 0.24f});
drawMesh(spokeMesh, wheelMat, {0.95f, 0.55f, 0.15f});
ImGui_ImplOpenGL3_NewFrame();
ImGui_ImplGlfw_NewFrame();
ImGui::NewFrame();
ImGui::SetNextWindowPos(ImVec2(15, 15), ImGuiCond_FirstUseEver);
ImGui::SetNextWindowSize(ImVec2(360, 340), ImGuiCond_FirstUseEver);
ImGui::Begin("Seraph Engineering Controls");
if (ImGui::Button(isPlaying ? "Pause" : "Play", ImVec2(90, 0))) isPlaying = !isPlaying;
ImGui::SameLine();
if (ImGui::Button("Reset Sim", ImVec2(90, 0))) {
body_interface.SetAngularVelocity(wheel->GetID(), Vec3::sZero());
batteries[selBatt].reset();
}
ImGui::SeparatorText("Component Catalog");
if (ImGui::BeginCombo("Battery", batteries[selBatt].name.c_str())) {
for (int i = 0; i < (int)batteries.size(); ++i) {
if (ImGui::Selectable(batteries[i].name.c_str(), selBatt == i)) {
selBatt = i;
batteries[selBatt].reset();
}
}
ImGui::EndCombo();
}
if (ImGui::BeginCombo("Motor", motors[selMotor].name.c_str())) {
for (int i = 0; i < (int)motors.size(); ++i) {
if (ImGui::Selectable(motors[i].name.c_str(), selMotor == i)) selMotor = i;
}
ImGui::EndCombo();
}
ImGui::SeparatorText("Controller");
ImGui::SliderFloat("Throttle", &throttle, 0.0f, 1.0f, "%.2f");
ImGui::SeparatorText("Live Telemetry");
ImGui::Text("Wheel Speed:    %.1f RPM", telemetryRpm);
ImGui::Text("Terminal Volts: %.2f V", telemetryV);
ImGui::Text("Current Draw:   %.2f A", telemetryI);
ImGui::Text("Motor Torque:   %.3f Nm", telemetryTau);
ImGui::ProgressBar((float)batteries[selBatt].get_soc(), ImVec2(-1, 0), "Battery SOC");
ImGui::TextDisabled("Tip: Right-drag to orbit camera, scroll to zoom.");
ImGui::End();
ImGui::Render();
ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
glfwSwapBuffers(window);
}
ImGui_ImplOpenGL3_Shutdown();
ImGui_ImplGlfw_Shutdown();
ImGui::DestroyContext();
glfwDestroyWindow(window);
glfwTerminate();
UnregisterTypes();
delete Factory::sInstance;
return 0;
}















/*
#include <iostream>
#include <iomanip>
#include <cmath>
#include <algorithm>
#include <nlohmann/json.hpp>

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyActivationListener.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>

using json = nlohmann::json;
using namespace JPH;

// Minimal Jolt layer boilerplate
namespace Layers {
    static constexpr ObjectLayer NON_MOVING = 0;
    static constexpr ObjectLayer MOVING = 1;
    static constexpr ObjectLayer NUM_LAYERS = 2;
};

class BPLayerInterfaceImpl final : public BroadPhaseLayerInterface {
public:
    uint GetNumBroadPhaseLayers() const override { return 2; }
    BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer inLayer) const override {
        return BroadPhaseLayer(inLayer);
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(BroadPhaseLayer inLayer) const override {
        return inLayer == BroadPhaseLayer(0) ? "NON_MOVING" : "MOVING";
    }
#endif
};

class ObjectVsBroadPhaseLayerFilterImpl : public ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(ObjectLayer inLayer1, BroadPhaseLayer inLayer2) const override {
        return inLayer1 == Layers::MOVING || inLayer2 == BroadPhaseLayer(Layers::MOVING);
    }
};

class ObjectLayerPairFilterImpl : public ObjectLayerPairFilter {
public:
    bool ShouldCollide(ObjectLayer inObject1, ObjectLayer inObject2) const override {
        return inObject1 == Layers::MOVING || inObject2 == Layers::MOVING;
    }
};

// --- Smart Component Data Structures ---
struct BatterySpec {
    std::string name;
    double nominal_voltage;   // V
    double capacity_mah;      // mAh
    double internal_res_ohm;  // Ohms
    double charge_coulombs;   // Remaining charge in Coulombs (mAh * 3.6)

    void init() { charge_coulombs = capacity_mah * 3.6; }
    double get_soc() const { return std::clamp(charge_coulombs / (capacity_mah * 3.6), 0.0, 1.0); }
    double get_open_circuit_voltage() const {
        // Simple linear LiPo discharge curve (100% -> 1.12x nominal, 0% -> 0.85x nominal)
        return nominal_voltage * (0.85 + 0.27 * get_soc());
    }
};

struct MotorSpec {
    std::string name;
    double stall_torque_nm;   // Nm at nominal voltage
    double no_load_rpm;       // RPM at nominal voltage
    double nominal_voltage;   // V
    double resistance_ohm;    // Armature resistance

    double get_torque_constant() const {
        double stall_current = nominal_voltage / resistance_ohm;
        return stall_torque_nm / stall_current; // Kt (Nm / A)
    }
};

int main() {
    // 1. Initialize Jolt
    RegisterDefaultAllocator();
    Factory::sInstance = new Factory();
    RegisterTypes();

    TempAllocatorImpl temp_allocator(10 * 1024 * 1024);
    JobSystemThreadPool job_system(cMaxPhysicsJobs, cMaxPhysicsBarriers, 2);

    BPLayerInterfaceImpl bp_interface;
    ObjectVsBroadPhaseLayerFilterImpl obj_vs_bp;
    ObjectLayerPairFilterImpl obj_vs_obj;

    PhysicsSystem physics_system;
    physics_system.Init(1024, 0, 1024, 1024, bp_interface, obj_vs_bp, obj_vs_obj);
    BodyInterface& body_interface = physics_system.GetBodyInterface();

    // 2. Define Smart Components via JSON
    json battery_json = {
        {"name", "3S 2200mAh LiPo"},
        {"nominal_voltage", 11.1},
        {"capacity_mah", 2200.0},
        {"internal_res_ohm", 0.02}
    };
    json motor_json = {
        {"name", "775 Brushed DC Motor"},
        {"stall_torque_nm", 0.78},
        {"no_load_rpm", 12000.0},
        {"nominal_voltage", 12.0},
        {"resistance_ohm", 0.15}
    };

    BatterySpec battery{
        battery_json["name"], battery_json["nominal_voltage"],
        battery_json["capacity_mah"], battery_json["internal_res_ohm"], 0.0
    };
    battery.init();

    MotorSpec motor{
        motor_json["name"], motor_json["stall_torque_nm"],
        motor_json["no_load_rpm"], motor_json["nominal_voltage"],
        motor_json["resistance_ohm"]
    };

    // 3. Create Static Chassis Mount & Spinning Wheel in Jolt
    Body* mount = body_interface.CreateBody(BodyCreationSettings(
        new BoxShape(Vec3(0.2f, 0.2f, 0.2f)), RVec3(0, 1, 0), Quat::sIdentity(),
        EMotionType::Static, Layers::NON_MOVING
    ));
    body_interface.AddBody(mount->GetID(), EActivation::DontActivate);

    // Wheel: 0.1m radius, 0.05m half-width, 1.5 kg
    BodyCreationSettings wheel_settings(
        new CylinderShape(0.05f, 0.1f), RVec3(0.3f, 1.0f, 0.0f),
        Quat::sRotation(Vec3::sAxisZ(), 0.5f * JPH_PI),
        EMotionType::Dynamic, Layers::MOVING
    );
    wheel_settings.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
    wheel_settings.mMassPropertiesOverride.mMass = 1.5f;
    wheel_settings.mAngularDamping = 0.05f; // Bearing friction

    Body* wheel = body_interface.CreateBody(wheel_settings);
    body_interface.AddBody(wheel->GetID(), EActivation::Activate);

    // Hinge Joint (Motor Shaft along X-axis)
    HingeConstraintSettings hinge_settings;
    hinge_settings.mPoint1 = hinge_settings.mPoint2 = RVec3(0.2f, 1.0f, 0.0f);
    hinge_settings.mHingeAxis1 = hinge_settings.mHingeAxis2 = Vec3::sAxisX();
    Ref<HingeConstraint> hinge = static_cast<HingeConstraint*>(
        hinge_settings.Create(*mount, *wheel)
    );
    physics_system.AddConstraint(hinge);

    // 4. Simulate 3 Seconds at 60 Hz
    const double dt = 1.0 / 60.0;
    const double kt = motor.get_torque_constant();
    const double throttle = 1.0; // Full throttle

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "Time(s) | Batt(V) | Current(A) | Torque(Nm) | Wheel RPM | SOC(%)\n";
    std::cout << "------------------------------------------------------------------\n";

    for (int step = 0; step <= 180; ++step) {
        // Read current wheel angular velocity (rad/s) around X axis
        double omega = std::abs(wheel->GetAngularVelocity().GetX());
        double rpm = omega * 60.0 / (2.0 * M_PI);

        // Coupled Electrical Solver
        double v_oc = battery.get_open_circuit_voltage() * throttle;
        double back_emf = kt * omega;
        double total_r = motor.resistance_ohm + battery.internal_res_ohm;
        double current = std::max(0.0, (v_oc - back_emf) / total_r);
        double v_terminal = v_oc - current * battery.internal_res_ohm;
        double torque = kt * current;

        // Apply motor torque to wheel & drain battery
        wheel->AddTorque(Vec3(static_cast<float>(torque), 0.0f, 0.0f));
        battery.charge_coulombs -= current * dt;

        // Step Jolt Physics
        physics_system.Update(static_cast<float>(dt), 1, &temp_allocator, &job_system);

        if (step % 15 == 0) {
            std::cout << std::setw(7) << (step * dt) << " | "
                      << std::setw(7) << v_terminal << " | "
                      << std::setw(10) << current << " | "
                      << std::setw(10) << torque << " | "
                      << std::setw(9) << rpm << " | "
                      << std::setw(6) << (battery.get_soc() * 100.0) << "%\n";
        }
    }

    UnregisterTypes();
    delete Factory::sInstance;
    return 0;
}























/*
#include <iostream>
#include <nlohmann/json.hpp>
#include <Jolt/Jolt.h>

using json = nlohmann::json;

int main() {
    // 1. Test your Smart Component data format
    json motor = {
        {"name", "775 Brushed DC Motor"},
        {"mass_kg", 0.35},
        {"voltage_nominal", 12.0},
        {"stall_torque_nm", 0.78}
    };

    std::cout << "Loaded Component: " << motor["name"] 
              << " (" << motor["mass_kg"] << " kg)\n";
    std::cout << "Jolt Physics Header Linked Successfully!\n";
    return 0;
}*/
