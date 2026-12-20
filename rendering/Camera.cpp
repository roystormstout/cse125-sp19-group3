////////////////////////////////////////
// Camera.cpp
////////////////////////////////////////

#include "Camera.h"

////////////////////////////////////////////////////////////////////////////////

Camera::Camera() {
	Reset();
}

////////////////////////////////////////////////////////////////////////////////

void Camera::Update(float elapsed) {
	const auto step = (destination - cam_look_at) * (1.0f - expf(-24.0f * elapsed));
	cam_look_at += step;
	cam_pos += step;

	glm::mat4 view = glm::lookAt(cam_pos, cam_look_at, cam_up);

	// Compute perspective projection matrix
	glm::mat4 project = glm::perspective(glm::radians(FOV), Aspect, NearClip, FarClip);

	// Compute final view-projection matrix
	ViewProjectMtx = project * view;
}


void Camera::setDestination(glm::vec3 dest) {
	destination = dest;
}

void Camera::snapTo(glm::vec3 dest) {
	cam_pos += dest - cam_look_at;
	destination = cam_look_at = dest;
	Update();
}
////////////////////////////////////////////////////////////////////////////////

void Camera::Reset() {
	FOV=45.0f;
	Aspect=1.33f;
	NearClip=0.1f;
	FarClip=1000.0f;

	Distance=10.0f;
	Azimuth=0.0f;
	Incline=20.0f;


	cam_pos = glm::vec3(0.0f, 60.0f, 40.0f);
	cam_look_at = glm::vec3(0.0f, 0.0f, 0.0f);
	destination = glm::vec3(0.0f, 0.0f, 0.0f);
	cam_up = glm::vec3(0.0f, 1.0f, 0.0f);
}

////////////////////////////////////////////////////////////////////////////////

float Camera::GetDepth() {
	return (FarClip + NearClip) / (FarClip - NearClip) + 
		(1 / pow(pow(cam_pos.y, 2) + pow(cam_pos.z, 2), 0.5) * (-2 * FarClip)) / (FarClip - NearClip);
}
