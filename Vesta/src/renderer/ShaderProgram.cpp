#include "ShaderProgram.h"

#include <glad/glad.h>
#include <glm/gtc/type_ptr.hpp>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <filesystem>

ShaderProgram::ShaderProgram(const std::string& name, const std::filesystem::path& basePath) {
	this->name = name;

	std::filesystem::path vertexPath = basePath;
	std::filesystem::path fragmentPath = basePath;
	vertexPath += ".vert";
	fragmentPath += ".frag";

	std::string vertexSource = readFile(vertexPath);
	std::string fragmentSource = readFile(fragmentPath);

	unsigned int vertexShader   = compileShader(GL_VERTEX_SHADER, vertexSource);
	unsigned int fragmentShader = compileShader(GL_FRAGMENT_SHADER, fragmentSource);

	programID = glCreateProgram();
	glAttachShader(programID, vertexShader);
	glAttachShader(programID, fragmentShader);
	glLinkProgram(programID);

	int success = 0;
	char infoLog[512];

	glGetProgramiv(programID, GL_LINK_STATUS, &success);
	if (!success) {
		glGetProgramInfoLog(programID, 512, nullptr, infoLog);
		std::cerr << "ERROR: Failed to link shader program\n" << infoLog << '\n';
		throw std::runtime_error("Failed to link shader program");
	}

	glDeleteShader(vertexShader);
	glDeleteShader(fragmentShader);
}

std::filesystem::path ShaderProgram::getEngineShaderDirectory() {
	return std::filesystem::u8path(VESTA_ENGINE_SHADER_DIR);
}

ShaderProgram::~ShaderProgram() {
	if (programID != 0) {
		glDeleteProgram(programID);
	}
}

void ShaderProgram::use() const {
	glUseProgram(programID);
}

int ShaderProgram::getUniformLocation(std::string_view uniformName) const {
	auto it = uniformLocations.find(uniformName);
	if (it != uniformLocations.end())
		return it->second;

	uniformNames.emplace_back(uniformName);
	int location = glGetUniformLocation(programID, uniformNames.back().c_str());
	uniformLocations.emplace(std::string_view(uniformNames.back()), location);

	return location;
}

void ShaderProgram::setBool(std::string_view uniformName, bool value) const {
	glUniform1i(getUniformLocation(uniformName), (int)value);
}

void ShaderProgram::setInt(std::string_view uniformName, int value) const {
	glUniform1i(getUniformLocation(uniformName), value);
}

void ShaderProgram::setFloat(std::string_view uniformName, float value) const {
	glUniform1f(getUniformLocation(uniformName), value);
}

void ShaderProgram::setVec3(std::string_view uniformName, const glm::vec3& value) const {
	glUniform3fv(getUniformLocation(uniformName), 1, glm::value_ptr(value));
}

void ShaderProgram::setVec4(std::string_view uniformName, const glm::vec4& value) const {
	glUniform4fv(getUniformLocation(uniformName), 1, glm::value_ptr(value));
}

void ShaderProgram::setMat3(std::string_view uniformName, const glm::mat3& value) const {
	glUniformMatrix3fv(getUniformLocation(uniformName), 1, GL_FALSE, glm::value_ptr(value));
}

void ShaderProgram::setMat4(std::string_view uniformName, const glm::mat4& value) const {
	glUniformMatrix4fv(getUniformLocation(uniformName), 1, GL_FALSE, glm::value_ptr(value));
}

unsigned int ShaderProgram::getID() const {
	return programID;
}

std::string ShaderProgram::readFile(const std::filesystem::path& path) {
	std::ifstream file(path);
	if (!file.is_open()) {
		std::cerr << "ERROR: Failed to open shader file: " << path << '\n';
		throw std::runtime_error("Failed to open shader file");
	}

	std::stringstream buffer;
	buffer << file.rdbuf();
	file.close();
	return buffer.str();
}

unsigned int ShaderProgram::compileShader(unsigned int type, const std::string& source) {
	unsigned int shader = glCreateShader(type);
	const char* src = source.c_str();

	glShaderSource(shader, 1, &src, nullptr);
	glCompileShader(shader);

	int success = 0;
	char infoLog[512];

	glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
	if (!success) {
		glGetShaderInfoLog(shader, 512, nullptr, infoLog);

		std::cerr << "ERROR: " << (type == GL_VERTEX_SHADER ? "Vertex" : "Fragment")
			<< " shader compilation failed:\n"
			<< infoLog << '\n';
		throw std::runtime_error("Shader compilation failed");
	}

	return shader;
}