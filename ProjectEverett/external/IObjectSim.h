#pragma once
#pragma warning(disable : 4250) // GCC and Clang treat automatic dominance resolve as a feature

#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"
#include "glm/gtc/type_ptr.hpp"

#include <string>

#define Linkable // Linkable methods allow chained execution

class IObjectSim
{
public:
	enum class Direction
	{
		Forward,
		Backward,
		Left,
		Right,
		Up,
		Down
	};

	enum class Axis
	{
		X, Y, Z
	};

	enum class LinkableFuncNames
	{
		SetEnable,
		InvertMovement,
		SetMovementSpeed,
		SetPositionVector,
		SetScaleVector,
		SetOrientation,
		SetTransform,
		DisableDirection,
		EnableDirection,
		EnableAllDirections,
		SetLastPosition,
		SetLastScale,
		SetLastOrientation,
		SetLastTransform,
		MoveInDirection,
		MoveByAxis,
		LimitRotations,
		Rotate,
		RotateTowards,
		RevolveAround,
		LookAt,
		_SIZE
	};

	// Radians are stored
	struct Rotation : glm::vec3
	{
		constexpr Rotation(const glm::vec3& axis = {}) : glm::vec3(axis) {}
		constexpr Rotation(float pitch, float yaw, float roll) : Rotation(glm::vec3{ pitch, yaw, roll }) {}

		constexpr float GetPitch() const { return x; };
		constexpr float GetYaw()   const { return y; };
		constexpr float GetRoll()  const { return z; };

		constexpr bool Zeroed() const { return (x + y + z) == 0.0f; }
		constexpr void ZeroOut() { x = y = z = 0.0f; }

		constexpr Rotation& operator+=(const Rotation& toRotate)
		{
			x += toRotate.x;
			y += toRotate.y;
			z += toRotate.z;

			return *this;
		}
	};

	// Automatic degree to radian converter constructor
	struct RotationDegrees : Rotation
	{
		constexpr RotationDegrees(float pitchDegrees, float yawDegrees, float rollDegrees)
			: Rotation(glm::radians(pitchDegrees), glm::radians(yawDegrees), glm::radians(rollDegrees)) {}
	};

	constexpr static float fullRotation = 2.0f * glm::pi<float>();

	constexpr static inline const glm::vec3 worldRight{ 1, 0, 0 };
	constexpr static inline const glm::vec3 worldUp   { 0, 1, 0 };
	constexpr static inline const glm::vec3 worldFront{ 0, 0, 1 };

	virtual std::string GetThisObjectTypeNameStr() = 0;

	virtual const char* GetName() = 0;
	virtual size_t GetIndex() = 0;

	Linkable virtual void SetEnable(bool value = true, bool executeLinkedObjects = true) = 0;
	virtual bool IsEnabled() = 0;

	Linkable virtual void InvertMovement(bool value = true, bool executeLinkedObjects = true) = 0;
	virtual bool IsMovementInverted() = 0;

	Linkable virtual void SetMovementSpeed(float speed, bool executeLinkedObjects = true) = 0;
	virtual float GetMovementSpeed() = 0;

	Linkable virtual void SetPositionVector(IObjectSim& obj, bool executeLinkedObjects = true) = 0;
	Linkable virtual void SetScaleVector(IObjectSim& obj, bool executeLinkedObjects = true) = 0;
	Linkable virtual void SetOrientation(IObjectSim& obj, bool executeLinkedObjects = true) = 0;

	Linkable virtual void SetPositionVector(const glm::vec3& vect, bool executeLinkedObjects = true) = 0;
	Linkable virtual void SetScaleVector(const glm::vec3& vect, bool executeLinkedObjects = true) = 0;
	Linkable virtual void SetOrientation(const glm::quat& quat, bool executeLinkedObjects = true) = 0;

	Linkable virtual void SetTransform(IObjectSim& obj, bool executeLinkedObjects = true) = 0;

	virtual glm::vec3 GetUpVector() = 0;
	virtual glm::vec3 GetFrontVector() = 0;

	virtual const glm::vec3& GetPositionVectorAddr() = 0;
	virtual const glm::vec3& GetScaleVectorAddr() = 0;
	virtual const glm::quat& GetOrientationAddr() = 0;

	Linkable virtual void DisableDirection(Direction dir, bool executeLinkedObjects = true) = 0;
	Linkable virtual void EnableDirection(Direction dir, bool executeLinkedObjects = true) = 0;
	Linkable virtual void EnableAllDirections(bool executeLinkedObjects = true) = 0;
	virtual size_t GetAmountOfDisabledDirs() = 0;

	Linkable virtual void SetLastPosition(bool executeLinkedObjects = true) = 0;
	Linkable virtual void SetLastScale(bool executeLinkedObjects = true) = 0;
	Linkable virtual void SetLastOrientation(bool executeLinkedObjects = true) = 0;
	Linkable virtual void SetLastTransform(bool executeLinkedObjects = true) = 0;
	Linkable virtual void MoveInDirection(
		Direction dir, const glm::vec3& limitAxis = { 1.0f, 1.0f, 1.0f }, bool executeLinkedObjects = true
	) = 0;
	Linkable virtual void MoveByAxis(
		const glm::vec3& axis, const glm::vec3& limitAxis = { 1.0f, 1.0f, 1.0f }, bool executeLinkedObjects = true
	) = 0;
	Linkable virtual void MoveByAxis(
		Axis axis, const glm::vec3& limitAxis = { 1.0f, 1.0f, 1.0f }, bool executeLinkedObjects = true
	) = 0;

	Linkable virtual void LimitRotations(
		const Rotation& min, const Rotation& max, bool executeLinkedObjects = true
	) = 0;
	Linkable virtual void Rotate(const Rotation& toRotate, bool executeLinkedObjects = true) = 0;
	Linkable virtual void RotateTowards(
		IObjectSim& obj, float rotationSpeed = 1.0f, bool executeLinkedObjects = true
	) = 0;
	Linkable virtual void RotateTowards(
		const glm::vec3& point, float rotationSpeed = 1.0f, bool executeLinkedObjects = true
	) = 0;
	Linkable virtual void RevolveAround(const Rotation& toRotate, IObjectSim& obj, bool executeLinkedObjects = true) = 0;
	Linkable virtual void RevolveAround(
		const Rotation& toRotate, const glm::vec3& centerPos, bool executeLinkedObjects = true
	) = 0;
	Linkable virtual void LookAt(IObjectSim& obj, bool executeLinkedObjects = true) = 0;
	Linkable virtual void LookAt(const glm::vec3& pointToLookAt, bool executeLinkedObjects = true) = 0;

	virtual IObjectSim& LinkObject(IObjectSim& objectToLink) = 0;
	virtual void UnlinkObject(IObjectSim& objectToUnlink) = 0;
	virtual void EnableObjectLinking(bool val = true) = 0; // By default enabled.
	// All enabled by default
	virtual void EnableLinkedExecutionForFunc(LinkableFuncNames linkFuncName, bool value = true) = 0;
};

inline glm::quat CalcOrientationFromRotation(const IObjectSim::Rotation& toRotate)
{
	glm::quat pitch = glm::angleAxis(toRotate.GetPitch(), IObjectSim::worldRight);
	glm::quat yaw = glm::angleAxis(toRotate.GetYaw(), IObjectSim::worldUp);
	glm::quat roll = glm::angleAxis(toRotate.GetRoll(), IObjectSim::worldFront);

	return pitch * yaw * roll;
}