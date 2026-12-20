#include <iostream>
#include <fstream>
#include <map>
#include <functional>
#include <Windows.h>

#ifdef _HAS_CXX17
#include <filesystem>
#endif

#include <assimp/Importer.hpp>
#include "assimp/scene.h"
#include "assimp/postprocess.h"
#include "assimp/matrix4x4.h"

#include "FileLoader.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "SolidSim.h"

#include <ft2build.h>
#include FT_FREETYPE_H  

#define DR_WAV_IMPLEMENTATION
#include <DrWav/dr_wav.h>

#include "openssl/evp.h"

#include "EverettStructs.h"
#include "StringCast.h"
#include "OutputUtils.h"

void ConvertFromAssimpToGLM(const aiMatrix4x4& assimpMatrix, glm::mat4& glmMatrix)
{
	glmMatrix = {
		assimpMatrix.a1, assimpMatrix.b1, assimpMatrix.c1, assimpMatrix.d1,
		assimpMatrix.a2, assimpMatrix.b2, assimpMatrix.c2, assimpMatrix.d2,
		assimpMatrix.a3, assimpMatrix.b3, assimpMatrix.c3, assimpMatrix.d3,
		assimpMatrix.a4, assimpMatrix.b4, assimpMatrix.c4, assimpMatrix.d4
	};
}

void ConvertFromAssimpToGLM(const aiVector3D& assimpVect, glm::vec3& glmVect)
{
	for (size_t axis = 0; axis < 3; ++axis)
	{
		glmVect[axis] = assimpVect[static_cast<unsigned int>(axis)];
	}
}

void ConvertFromAssimpToGLM(const aiQuaternion& assimpQuat, glm::quat& glmQuat)
{
	glmQuat.x = assimpQuat.x;
	glmQuat.y = assimpQuat.y;
	glmQuat.z = assimpQuat.z;
	glmQuat.w = assimpQuat.w;
}

template<typename AssetType>
void FileLoader::AssetManager<AssetType>::DeleteAbsentAssets(const std::unordered_set<std::string>& assetsToKeep)
{
	for (auto iter = ownerContainer.begin(); iter != ownerContainer.end();)
	{
		if (!assetsToKeep.contains(iter->first))
		{
			iter = ownerContainer.erase(iter);
		}
		else
		{
			++iter;
		}
	}
}

std::string FileLoader::GetCurrentDir()
{
#ifdef _HAS_CXX17
	return std::filesystem::current_path().string();
#else
	char path[MAX_PATH];
	GetCurrentDirectoryA(MAX_PATH, path);

	return path;
#endif
}

std::generator<std::string> FileLoader::GetFilesInDir(const std::string& dir)
{
	for (auto& entry : std::filesystem::directory_iterator(dir))
	{
		if (entry.is_regular_file())
		{
			co_yield entry.path().filename().string();
		}
	}
}

std::string FileLoader::GetFileFromPath(const std::string& dllPath)
{
	return dllPath.substr(dllPath.rfind('\\') + 1, std::string::npos);
}

std::string FileLoader::GetFileHash(const std::string& path)
{
	constexpr size_t BufferSize = 8192;

	std::ifstream file(path, std::ios::binary);

	if (!file)
	{
		std::cerr << "Cannot open " << path << '\n';
		return "";
	}

	EVP_MD_CTX* ctx = EVP_MD_CTX_new();
	EVP_DigestInit(ctx, EVP_sha256());

	std::vector<char> buffer(BufferSize);
	while (file.read(buffer.data(), buffer.size()) || file.gcount())
	{
		EVP_DigestUpdate(ctx, buffer.data(), file.gcount());
	}

	BYTE hash[EVP_MAX_BLOCK_LENGTH];
	EVP_DigestFinal(ctx, hash, nullptr);

	std::ostringstream res;
	for (BYTE c : hash)
	{
		res << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(c);
	}

	EVP_MD_CTX_free(ctx);

	return res.str();
}

void FileLoader::DeleteAllAbsentAssets(const EverettStructs::AssetPaths& assetPaths)
{
	modelLoader.DeleteAbsentAssets(assetPaths.modelPaths);
	audioLoader.DeleteAbsentAssets(assetPaths.soundPaths);
	dllLoader.FreeDllData();
}

bool FileLoader::ModelLoader::LoadTexture(
	const std::string& file, 
	LGLStructs::Texture& texture, 
	std::span<unsigned char> data
)
{
	stbi_set_flip_vertically_on_load(data.empty());

	texture.data = !data.empty() ?
		stbi_load_from_memory(
			data.data(), static_cast<int>(data.size()), &texture.width, &texture.height, &texture.channelAmount, 0
		) : stbi_load(file.c_str(), &texture.width, &texture.height, &texture.channelAmount, 0);

	if (texture.data)
	{
		std::string textureName = texture.name.size() ? texture.name : file;

		while (textureName.find('\\') != std::string::npos)
		{
			textureName = textureName.substr(textureName.find('\\') + 1);
		}

		texture.name = textureName;
		ownerContainer[file].textureMap[texture.name] = texture.data;

		return true;
	}

	return false;
}

FileLoader::FileLoader() {}

FileLoader::~FileLoader()
{
	dllLoader.FreeDllData();
}

FileLoader::ModelOwner::ModelOwner()
{
	model = std::make_shared<LGLStructs::ModelInfo>();
	modelAnim = std::make_shared<AnimSystem::ModelAnim>();
}

FileLoader::ModelOwner::~ModelOwner()
{
	for (auto& [textureName, textureData] : textureMap)
	{
		if (textureData)
		{
			stbi_image_free(textureData);
			textureData = nullptr;
		}
	}
}

struct FileLoader::ModelLoader::NewModelInfo
{
	const aiScene* handle;
	std::string name;
	std::string filename;
};

std::generator<std::string> FileLoader::ModelLoader::GetTextureFilenames(const std::string& path)
{
	auto GetTexturePath = [](const std::string& path)
	{
		return path.substr(0, path.rfind('\\') + 1) + "textures";
	};

	return GetFilesInDir(GetTexturePath(path));
}

LGLStructs::Mesh FileLoader::ModelLoader::ProcessMesh(
	NewModelInfo& newModel, const aiMesh* meshHandle, BoneMap& boneMap, TempTexMap& tempTexMap
)
{
	auto GetVertexParam = [&meshHandle](LGLStructs::Vertex::BasicVertexData whichData)
	{
		using BasicVertexData = LGLStructs::Vertex::BasicVertexData;

		aiVector3D* tempVector = nullptr;

		switch (whichData)
		{
		case BasicVertexData::Position:
			tempVector = meshHandle->mVertices;
			break;
		case BasicVertexData::Normal:
			tempVector = meshHandle->mNormals;
			break;
		case BasicVertexData::TexCoords:
			tempVector = meshHandle->mTextureCoords[0];
			break;
		case BasicVertexData::Tangent:
			tempVector = meshHandle->mTangents;
			break;
		case BasicVertexData::Bitangent:
			tempVector = meshHandle->mBitangents;
			break;
		default:
			std::unreachable();
		}

		return tempVector;
	};

	auto ProcessVerteces = [&meshHandle, &GetVertexParam](LGLStructs::Mesh& mesh)
	{
		mesh.vert.resize(meshHandle->mNumVertices);
		LGLStructs::Vertex* internalVertArray = mesh.vert.data();

		for (size_t vertData = 0; vertData < LGLStructs::BasicVertex::GetLocalMemberAmount(); ++vertData)
		{
			aiVector3D* assimpVect = GetVertexParam(static_cast<LGLStructs::Vertex::BasicVertexData>(vertData));

			if (assimpVect)
			{
				for (size_t i = 0; i < meshHandle->mNumVertices; ++i)
				{
					ConvertFromAssimpToGLM(assimpVect[i], internalVertArray[i][vertData]);
				}
			}
		}
	};

	auto ProcessBones = [&meshHandle](LGLStructs::Mesh& mesh, BoneMap& boneMap)
	{
		for (size_t i = 0; i < meshHandle->mNumBones; ++i)
		{
			aiBone* bone = meshHandle->mBones[i];

			std::string boneName = meshHandle->mBones[i]->mName.C_Str();

			if (boneMap.find(boneName) == boneMap.end())
			{
				boneMap[boneName].id = static_cast<int>(boneMap.size());
			}

			bool bonesSet = true;
			for (size_t j = 0; j < bone->mNumWeights; ++j)
			{
				aiVertexWeight& vertWeight = bone->mWeights[j];

				if (vertWeight.mWeight == 0.0f)
				{
					bonesSet = false;
					break;
				}
				
				mesh.vert[vertWeight.mVertexId].AddBoneData(boneMap[boneName].id, vertWeight.mWeight);
			}

			ConvertFromAssimpToGLM(bone->mOffsetMatrix, boneMap[boneName].offsetMatrix);
		}
	};

	auto ProcessFaces = [&meshHandle](LGLStructs::Mesh& mesh)
	{
		mesh.indices.reserve(meshHandle->mNumFaces);

		for (size_t i = 0; i < meshHandle->mNumFaces; ++i)
		{
			aiFace face = meshHandle->mFaces[i];

			for (size_t j = 0; j < face.mNumIndices; ++j)
			{
				mesh.indices.push_back(face.mIndices[j]);
			}
		}
	};

	auto ProcessTextures = [this, &meshHandle, &newModel](LGLStructs::Mesh& mesh, TempTexMap& tempTexMap)
	{
		using TextureType = LGLStructs::Texture::TextureType;

		struct TextureTypeInfo
		{
			TextureType lglTexType;
			aiTextureType assimpTexType;
			char filenameC;
		};

		static std::vector<TextureTypeInfo> textureTypeInfo
		{
			{TextureType::Diffuse,  aiTextureType_DIFFUSE,  'd'},
			{TextureType::Specular, aiTextureType_SPECULAR, 's'},
			{TextureType::Normal,   aiTextureType_NORMALS,  'n'},
			{TextureType::Height,   aiTextureType_HEIGHT,   'h'}
		};

		auto LoadTextureByMaterial = [this, &newModel](
			LGLStructs::Mesh& mesh, aiMaterial* material, size_t texTypeIndex, TempTexMap& tempTexMap
		)
		{
			/*
			auto CheckForAdditionalTextures = [this](LGLStructs::Mesh& mesh)
			{
				std::vector<bool> foundTexTypes(LGLStructs::Texture::GetTextureTypeAmount(), false);
				std::string name = mesh.textures.front().name;

				for (auto& tex : mesh.textures)
				{
					foundTexTypes[static_cast<int>(tex.type)] = true;
				}

				for(size_t i = 0; i < LGLStructs::Texture::GetTextureTypeAmount(); ++i)
				{
					if (!foundTexTypes[i])
					{
						//if(name.find('.') !)
						bool isUpper = std::isupper(name[name.find('.') - 1]);
						name[name.find('.') - 1] = isUpper ? std::toupper(textureTypeInfo[i].filenameC) : textureTypeInfo[i].filenameC;
						if (std::find(texturesFound.begin(), texturesFound.end(), name) != texturesFound.end())
						{
							mesh.textures.push_back({ name, static_cast<LGLStructs::Texture::TextureType>(i) });
						}
					}
				}
			};
			*/

			aiTextureType convertedType = textureTypeInfo[texTypeIndex].assimpTexType;

			for (size_t i = 0; i < material->GetTextureCount(convertedType); ++i)
			{
				aiString str;
				material->GetTexture(convertedType, static_cast<unsigned int>(i), &str);
				std::string_view strWithoutPrefix = str.C_Str();

				LGLStructs::Texture newTexture;

				newTexture.name = newModel.name + '_' + strWithoutPrefix.data();
				newTexture.type = textureTypeInfo[texTypeIndex].lglTexType;

				const aiTexture* embeddedTexture = newModel.handle->GetEmbeddedTexture(strWithoutPrefix.data());

				if (!ownerContainer[newModel.filename].textureMap.contains(newTexture.name))
				{
					LoadTexture(
						newModel.filename, newTexture,
						embeddedTexture ? 
						std::span{ reinterpret_cast<unsigned char*>(embeddedTexture->pcData), embeddedTexture->mWidth } : 
						std::span<unsigned char>{}
					);
					tempTexMap.emplace(newTexture.name, newTexture);
				}
				else
				{
					newTexture = tempTexMap[newTexture.name];
				}

				if (newTexture.data)
				{
					mesh.textures.push_back(std::move(newTexture));
				}
			}
		};

		aiMaterial* material = newModel.handle->mMaterials[meshHandle->mMaterialIndex];

		for (size_t i = 0; i < LGLStructs::Texture::GetTextureTypeAmount(); ++i)
		{
			LoadTextureByMaterial(mesh, material, i, tempTexMap);
		}

		float shininessBase = 1.0f;
		float shininessStr = 1.0f;

		material->Get(AI_MATKEY_SHININESS, shininessBase);
		material->Get(AI_MATKEY_SHININESS_STRENGTH, shininessStr);

		mesh.shininess = std::max(shininessBase * shininessStr, 1.0f);
	};

	LGLStructs::Mesh mesh;

	ProcessVerteces(mesh);
	ProcessFaces(mesh);
	ProcessTextures(mesh, tempTexMap);
	ProcessBones(mesh, boneMap);

	return mesh;
}

void FileLoader::ModelLoader::ProcessNodeForModelInfo(
	NewModelInfo& newModel, aiNode* nodeHandle, std::weak_ptr<LGLStructs::ModelInfo> model, BoneMap& boneMap, 
	TempTexMap& tempTexMap
)
{
	for (size_t i = 0; i < nodeHandle->mNumMeshes; ++i)
	{
		aiMesh* meshHandle = newModel.handle->mMeshes[nodeHandle->mMeshes[i]];
		model.lock()->AddMesh(ProcessMesh(newModel, meshHandle, boneMap, tempTexMap), meshHandle->mName.C_Str());
	}

	for (size_t i = 0; i < nodeHandle->mNumChildren; ++i)
	{
		ProcessNodeForModelInfo(newModel, nodeHandle->mChildren[i], model, boneMap, tempTexMap);
	}
}

void FileLoader::ModelLoader::ProcessNodeForBoneTree(
	const std::string& rootNodeName, aiNode* nodeHandle, BoneMap& boneMap,
	AnimSystem::BoneTree::TreeManagerNode* parentTreeNode, glm::mat4& globalTransform
)
{
	std::string nodeName = nodeHandle->mName.C_Str();

	AnimSystem::BoneTree::TreeManagerNode* currentNode = parentTreeNode;
	AnimSystem::BoneInfo* currentBoneInfo = &parentTreeNode->GetValue();

	if (nodeName != rootNodeName)
	{
		parentTreeNode->AddNode(nodeName, {});
		currentNode = parentTreeNode->FindNodeBy(nodeName);
		currentBoneInfo = &currentNode->GetValue();
		ConvertFromAssimpToGLM(nodeHandle->mTransformation, currentBoneInfo->localTransform);
		globalTransform = currentBoneInfo->globalTransform = parentTreeNode->GetValue().globalTransform * currentBoneInfo->localTransform;
	}
	else
	{
		ConvertFromAssimpToGLM(nodeHandle->mTransformation, currentBoneInfo->localTransform);
		globalTransform = currentBoneInfo->globalTransform = currentBoneInfo->localTransform;
	}

	if (boneMap.find(nodeName) != boneMap.end())
	{
		currentBoneInfo->id = boneMap[nodeName].id;
		currentBoneInfo->offsetMatrix = boneMap[nodeName].offsetMatrix;
	}

	for (size_t i = 0; i < nodeHandle->mNumChildren; ++i)
	{
		ProcessNodeForBoneTree(rootNodeName, nodeHandle->mChildren[i], boneMap, currentNode, globalTransform);
	}
}

template<typename AssimpType, typename GLMCont>
void FileLoader::ModelLoader::ParseAnimInfo(AssimpType* keys, size_t keyAmount, GLMCont& glmCont)
{
	if (keys && keyAmount)
	{
		glmCont.reserve(keyAmount);
	
		for (size_t animInfoIndex = 0; animInfoIndex < keyAmount; ++animInfoIndex)
		{
			glmCont.push_back({});
			glmCont.back().first = (keys + animInfoIndex)->mTime;

			ConvertFromAssimpToGLM((keys + animInfoIndex)->mValue, glmCont.back().second);
		}
	}
}

void FileLoader::ModelLoader::SetGlobalInverseTransform(
	const std::string& rootNodeName, std::weak_ptr<AnimSystem::ModelAnim> modelAnim
)
{
	auto modelAnimPtr = modelAnim.lock();
	glm::mat4 rootTransform = modelAnimPtr->boneTree.FindNodeBy(rootNodeName)->GetValue().globalTransform;
	modelAnimPtr->globalInverseTransform = glm::inverse(rootTransform);

	// Maybe should be expanded to allow for different rotations, but Y-up is a common problem
	if (rootTransform[1][2] < 0)
	{
		modelAnimPtr->globalInverseTransform = glm::rotate(
			modelAnimPtr->globalInverseTransform,
			glm::radians(-90.0f), 
			{ 1.0, 0.0, 0.0 }
		);
	}
}

void FileLoader::ModelLoader::LoadAnimations(
	NewModelInfo& newModel, AnimSystem::AnimKeyMap& animKeyMap, AnimSystem::AnimInfoVect& animInfoVect
)
{
	size_t animAmount = newModel.handle->mNumAnimations;

	for (size_t animIndex = 0; animIndex < animAmount; ++animIndex)
	{
		const aiAnimation* animHandle = newModel.handle->mAnimations[animIndex];

		if (animHandle)
		{
			animInfoVect.push_back({ animHandle->mName.C_Str(), animHandle->mDuration , animHandle->mTicksPerSecond });

			for (size_t channelIndex = 0; channelIndex < animHandle->mNumChannels; ++channelIndex)
			{
				const aiNodeAnim* animNode = animHandle->mChannels[channelIndex];

				AnimSystem::AnimKeys currentAnimInfo;

				ParseAnimInfo(animNode->mPositionKeys, animNode->mNumPositionKeys, currentAnimInfo.positionKeys);
				ParseAnimInfo(animNode->mRotationKeys, animNode->mNumRotationKeys, currentAnimInfo.rotationKeys);
				ParseAnimInfo(animNode->mScalingKeys,  animNode->mNumScalingKeys,  currentAnimInfo.scalingKeys );

				std::string nodeName = animNode->mNodeName.C_Str();
				if (animKeyMap.find(nodeName) == animKeyMap.end())
				{
					animKeyMap[nodeName].resize(animAmount);
				}

				animKeyMap[nodeName][animIndex] = currentAnimInfo;
			}
		}
	}
}

bool FileLoader::ModelLoader::LoadModel(
	const std::string& file, const std::string& name,
	std::weak_ptr<LGLStructs::ModelInfo>& model, std::weak_ptr<AnimSystem::ModelAnim>& modelAnim
)
{
	if (!ownerContainer.contains(file))
	{
		Assimp::Importer importer;

		NewModelInfo newModel = { 
			importer.ReadFile(file, aiProcess_Triangulate | aiProcess_FlipUVs | aiProcess_LimitBoneWeights), name, file
		};

		if (!newModel.handle || newModel.handle->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !newModel.handle->mRootNode)
		{
			std::cerr << "AssimpHelper error moduleHandle is invalid\n";
			return false;
		}

		ownerContainer.try_emplace(file);

		if (file.substr(file.find('.')) == ".obj")
		{
			GetTextureFilenames(file);
		}

		BoneMap boneMap;
		TempTexMap tempTexMap;

		model = ownerContainer[file].model;
		modelAnim = ownerContainer[file].modelAnim;

		auto& modelPtr = ownerContainer[file].model;
		auto& modelAnimPtr = ownerContainer[file].modelAnim;

		auto rootNode = newModel.handle->mRootNode;

		ProcessNodeForModelInfo(newModel, rootNode, model, boneMap, tempTexMap);

		modelPtr->RecheckIfTextureless();
		modelPtr->NormalizeAllEmptyWeights();

		modelAnimPtr->boneAmount = boneMap.size();

		glm::mat4 globalTransform = glm::mat4(1.0f);
		std::string rootNodeName = newModel.handle->mRootNode->mName.C_Str();
		modelAnimPtr->boneTree.AddRootNode(rootNodeName, {});

		ProcessNodeForBoneTree(
			rootNodeName, rootNode, boneMap, modelAnimPtr->boneTree.FindNodeBy(rootNodeName), globalTransform
		);
		SetGlobalInverseTransform(rootNodeName, modelAnim);
		LoadAnimations(newModel, modelAnimPtr->animKeyMap, modelAnimPtr->animInfoVect);
	}
	else
	{
		model = ownerContainer[file].model;
		modelAnim = ownerContainer[file].modelAnim;
	}

	return true;
}

template<typename FuncType, typename... ParamTypes>
void FileLoader::DLLLoader::ScriptDLLInfo::ExecuteFunc(FuncType&& func, ParamTypes&&... values) const
{
	std::lock_guard<std::mutex> lock(mux);

	if (func)
	{
		func(std::forward<ParamTypes>(values)...);
	}
}

template<typename FuncType>
bool FileLoader::DLLLoader::ScriptDLLInfo::ReadFuncFromDLLByName(FuncType& func, const char* name)
{
	return (func = reinterpret_cast<FuncType>(GetProcAddress(dllHandle, name)));
}

FileLoader::DLLLoader::ScriptDLLInfo::~ScriptDLLInfo()
{
	Unload();
}

void FileLoader::DLLLoader::ScriptDLLInfo::SetDLLHandle(HMODULE dllHandle)
{
	this->dllHandle = dllHandle;
}

bool FileLoader::DLLLoader::ScriptDLLInfo::ReadInitFuncFromDLL()
{
	return ReadFuncFromDLLByName(scriptInitFunc, scriptInitFuncName);
}

bool FileLoader::DLLLoader::ScriptDLLInfo::ReadMainFuncFromDLL()
{
	return ReadFuncFromDLLByName(mainFunc, mainScriptFuncName);
}

bool FileLoader::DLLLoader::ScriptDLLInfo::ReadCleanupFuncFromDLL()
{
	return ReadFuncFromDLLByName(cleanUpFunc, cleanUpFuncName);
}

HMODULE FileLoader::DLLLoader::ScriptDLLInfo::GetDllHandle() const noexcept
{
	return dllHandle;
}

void FileLoader::DLLLoader::ScriptDLLInfo::ExecuteInitFunc(void* engineInter) const
{
	ExecuteFunc(scriptInitFunc, engineInter);
	scriptInitCalled = true;
}

void FileLoader::DLLLoader::ScriptDLLInfo::ExecuteMainFunc() const
{
	if (scriptInitCalled)
	{
		ExecuteFunc(mainFunc);
	}
}

void FileLoader::DLLLoader::ScriptDLLInfo::Unload()
{
	if (dllHandle)
	{
		std::lock_guard<std::mutex> lock(mux);

		if (cleanUpFunc)
		{
			cleanUpFunc();
		}

		FreeLibrary(dllHandle);

		scriptInitCalled = false;
		dllHandle = nullptr;
		scriptInitFunc = nullptr;
		mainFunc = nullptr;
		cleanUpFunc = nullptr;
	}
}

bool FileLoader::DLLLoader::PreloadDLL(const std::string& dllPath)
{
	HMODULE dllHandle = LoadLibraryExA(
		dllPath.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE
	);

	if (dllHandle)
	{
		dllHandleMap.try_emplace(dllPath);
		FreeLibrary(dllHandle);

		return true;
	}

	return false;
}

bool FileLoader::DLLLoader::LoadDLL(const std::string& dllPath)
{
	HMODULE dllHandle = GetModuleHandleA(dllPath.c_str());

	if (!dllHandle)
	{
		dllHandle = LoadLibraryA(dllPath.c_str());
	}

	if (dllHandle)
	{
		SetNewDLLHandle(dllPath, dllHandle, dllHandleMap.try_emplace(dllPath).first->second);
	}
	
	return dllHandle;
}

void FileLoader::DLLLoader::ExecuteScriptInitFor(const std::string& dllPath, IEverettEngine& engine)
{
	dllHandleMap[dllPath].ExecuteInitFunc(&engine);
}

void FileLoader::DLLLoader::SetNewDLLHandle(const std::string& dllPath, HMODULE dllHandle, ScriptDLLInfo& dllInfo)
{
	dllInfo.SetDLLHandle(dllHandle);

	std::cout << "Loaded " << GetFileFromPath(dllPath) << '\n';

	OutputUtils::LogOrError(dllInfo.ReadMainFuncFromDLL(), "Main script func load");
	OutputUtils::LogOrError(dllInfo.ReadCleanupFuncFromDLL(), "Cleanup script func load");
	OutputUtils::LogOrError(dllInfo.ReadInitFuncFromDLL(), "Init script func load");
}

EverettStructs::DLLLoadState FileLoader::DLLLoader::CheckDLLState(const std::string& dllPath)
{
	if (auto iter = dllHandleMap.find(dllPath); iter != dllHandleMap.end())
	{
		return iter->second.GetDllHandle() ? EverettStructs::DLLLoadState::Loaded : EverettStructs::DLLLoadState::Preloaded;
	}

	return EverettStructs::DLLLoadState::Unloaded;
}

bool FileLoader::DLLLoader::AnyDLLOnState(EverettStructs::DLLLoadState state)
{
	switch (state)
	{
	case EverettStructs::DLLLoadState::Unloaded:
		ThrowExceptionWMessage("Incorrect state to check for dll");
	case EverettStructs::DLLLoadState::Preloaded:
		return !dllHandleMap.empty();
	case EverettStructs::DLLLoadState::Loaded:
		return std::any_of(
			dllHandleMap.begin(), dllHandleMap.end(), [](const auto& info) { return info.second.GetDllHandle(); }
		);
	default:
		std::unreachable();
	}
}

void FileLoader::DLLLoader::UnloadScriptDLLs()
{
	for (auto& dllHandle : dllHandleMap)
	{
		dllHandle.second.Unload();
		std::cout << "Unloaded " << dllHandle.first << '\n';
	}
}

std::generator<EverettStructs::BasicFileInfo> FileLoader::DLLLoader::GetScriptDllsOnState(
	EverettStructs::DLLLoadState state
)
{
	CheckAndThrowExceptionWMessage((state != EverettStructs::DLLLoadState::Unloaded), "Incorrect state to check for dll");

	for (auto& [dllPath, handleInfo] : dllHandleMap)
	{
		if (state == EverettStructs::DLLLoadState::Preloaded || handleInfo.GetDllHandle())
		{
			co_yield { dllPath, GetFileFromPath(dllPath), GetFileHash(dllPath) };
		}
	}
}

void FileLoader::DLLLoader::FreeDllData()
{
	UnloadScriptDLLs();

	dllHandleMap.clear();
}

void FileLoader::DLLLoader::ExecuteAllMainScriptFuncs()
{
	for (auto& [_, dllInfo] : dllHandleMap)
	{
		dllInfo.ExecuteMainFunc();
	}
}

FileLoader::FontLoader::FontLoader()
{
	CheckAndThrowExceptionWMessage(!FT_Init_FreeType(&ft), "Cannot init FreeType lib");
}

FileLoader::FontLoader::~FontLoader()
{
	for (auto& faceInfo : fontToFaceMap)
	{
		FreeFaceInfoByFont(faceInfo.first);
	}
	fontToFaceMap.clear();

	FT_Done_FreeType(ft);
}

std::string FileLoader::FontLoader::LoadFontFromPath(const std::string& fontPath, int fontSize)
{
	std::string fontName = fontPath.substr(fontPath.rfind('\\') + 1, std::string::npos);
	std::string realPath = GetCurrentDir() + '\\' + fontPath;

	fontToFaceMap[fontName] = {};

	int failure = FT_New_Face(ft, realPath.c_str(), 0, &fontToFaceMap[fontName].face);

	CheckAndThrowExceptionWMessage(!failure, "Failed to load font");

	failure = !failure && FT_Set_Pixel_Sizes(fontToFaceMap[fontName].face, 0, fontSize);

	CheckAndThrowExceptionWMessage(!failure, "Cannot set font size");

	if (failure)
	{
		fontToFaceMap.erase(fontName);
		return "";
	}

	return fontName;
}

LGLStructs::GlyphTexture FileLoader::FontLoader::GetGlyphTextureOf(const std::string& fontName, char c)
{
	if (fontToFaceMap.contains(fontName))
	{
		return GetGlyphTextureOfImpl(fontToFaceMap[fontName], c);
	}

	ThrowExceptionWMessage("Invalid font name");
}

LGLStructs::GlyphInfo& FileLoader::FontLoader::GetAllGlyphTextures(const std::string& fontName)
{
	if (fontToFaceMap.contains(fontName))
	{
		if (!fontToFaceMap[fontName].glyphInfo.glyphs.size())
		{
			fontToFaceMap[fontName].glyphInfo.fontName = fontName;
			for (char c = 32; c < 127; ++c)
			{
				fontToFaceMap[fontName].glyphInfo.glyphs.emplace(c, GetGlyphTextureOfImpl(fontToFaceMap[fontName], c));
			}
		}

		return fontToFaceMap[fontName].glyphInfo;
	}

	ThrowExceptionWMessage("Invalid font name");
}

LGLStructs::GlyphTexture FileLoader::FontLoader::GetGlyphTextureOfImpl(FaceInfo& faceInfo, char c)
{
	if (!FT_Load_Char(faceInfo.face, c, FT_LOAD_RENDER))
	{
		auto glyphToUse = faceInfo.face->glyph;

		if (glyphToUse)
		{
			size_t bufferSize = glyphToUse->bitmap.width * glyphToUse->bitmap.rows;
			faceInfo.glyphData[c].resize(bufferSize);
			std::memcpy(faceInfo.glyphData[c].data(), glyphToUse->bitmap.buffer, bufferSize);

			return {
				c,
				faceInfo.glyphData[c].data(),
				static_cast<int>(glyphToUse->bitmap.width),
				static_cast<int>(glyphToUse->bitmap.rows),
				glyphToUse->bitmap_left,
				glyphToUse->bitmap_top,
				glyphToUse->advance.x
			};
		}
	}

	ThrowExceptionWMessage("Could not load glyph");
}

void FileLoader::FontLoader::FreeFaceInfoByFont(const std::string& fontName, bool keepGlyphData)
{
	if (fontToFaceMap.contains(fontName))
	{
		FT_Done_Face(fontToFaceMap[fontName].face);
		fontToFaceMap[fontName].face = nullptr;

		if (!keepGlyphData)
		{
			fontToFaceMap[fontName].glyphData.clear();
		}

		return;
	}

	ThrowExceptionWMessage("Invalid font name");
}

WavData FileLoader::AudioLoader::GetWavDataFromFile(const std::string& fileName)
{
	WavDataOwner wavDataOwn;
	WavData wavData;
	bool success = true;

	if (!ownerContainer.contains(fileName))
	{
		wavDataOwn.data = std::shared_ptr<float>(
			drwav_open_file_and_read_pcm_frames_f32(
				fileName.c_str(), &wavDataOwn.channels, &wavDataOwn.sampleRate, &wavDataOwn.totalPCMFrameCount, nullptr
			), 
			[] (float* data) { drwav_free(data, nullptr); }
		);

		if (wavDataOwn.data)
		{
			wavDataOwn.duration = static_cast<double>(wavDataOwn.totalPCMFrameCount) / wavDataOwn.sampleRate;
			ownerContainer[fileName] = std::move(wavDataOwn);
		}
		else
		{
			success = false;
		}
	}

	if (success)
	{
		wavData = ownerContainer[fileName];
		wavData.fileName = fileName;
	}

	return wavData;
}
