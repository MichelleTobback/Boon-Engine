#include "Renderer/ShaderCompiler/ShaderBSLCompiler.h"
#include <BoonDebug/Logger.h>

#include <algorithm>
#include <cctype>
#include <sstream>
#include <unordered_map>

namespace Boon
{
    namespace
    {
        enum class StageKind
        {
            None,
            Vertex,
            Fragment
        };

        struct Field
        {
            std::string Type;
            std::string Name;
            bool Flat = false;
        };

        struct UniformBlock
        {
            std::string Name;
            uint32_t Set = 0;
            uint32_t Binding = 0;
            std::string Body;
        };

        struct TextureDecl
        {
            std::string Type;
            std::string Name;
            uint32_t Set = 0;
            uint32_t Binding = 0;
            uint32_t Count = 1;
        };

        struct StageAST
        {
            StageKind Kind = StageKind::None;
            std::string Name;

            std::vector<Field> Inputs;
            std::vector<Field> Outputs;
            std::vector<UniformBlock> Uniforms;
            std::vector<TextureDecl> Textures;

            std::string Code;
        };

        static std::string Trim(std::string value)
        {
            auto isSpace = [](unsigned char c)
                {
                    return std::isspace(c) != 0;
                };

            value.erase(
                value.begin(),
                std::find_if(value.begin(), value.end(), [&](char c)
                    {
                        return !isSpace(static_cast<unsigned char>(c));
                    }));

            value.erase(
                std::find_if(value.rbegin(), value.rend(), [&](char c)
                    {
                        return !isSpace(static_cast<unsigned char>(c));
                    }).base(),
                        value.end());

            return value;
        }

        static bool StartsWith(const std::string& value, const std::string& prefix)
        {
            return value.rfind(prefix, 0) == 0;
        }

        static void ReplaceAll(std::string& value, const std::string& from, const std::string& to)
        {
            if (from.empty())
                return;

            size_t pos = 0;
            while ((pos = value.find(from, pos)) != std::string::npos)
            {
                value.replace(pos, from.size(), to);
                pos += to.size();
            }
        }

        static size_t FindMatchingBrace(const std::string& source, size_t open)
        {
            if (open == std::string::npos || open >= source.size() || source[open] != '{')
                return std::string::npos;

            int depth = 0;

            for (size_t i = open; i < source.size(); ++i)
            {
                if (source[i] == '{')
                    depth++;
                else if (source[i] == '}')
                {
                    depth--;

                    if (depth == 0)
                        return i;
                }
            }

            return std::string::npos;
        }

        static std::string Between(const std::string& source, size_t open, size_t close)
        {
            if (open == std::string::npos || close == std::string::npos || close <= open)
                return {};

            return source.substr(open + 1, close - open - 1);
        }

        static bool IsIntegerField(const Field& field)
        {
            return field.Type == "int" ||
                field.Type == "ivec2" ||
                field.Type == "ivec3" ||
                field.Type == "ivec4";
        }

        static bool ShouldSkipFragmentOutput(const Field& output, const ShaderBSLCompileOptions& options)
        {
            return options.Backend == RHIBackend::OpenGLES && IsIntegerField(output);
        }

        static void RemoveSkippedFragmentOutputAssignments(
            std::string& code,
            const StageAST& stage,
            const ShaderBSLCompileOptions& options)
        {
            if (stage.Kind != StageKind::Fragment)
                return;

            for (const auto& output : stage.Outputs)
            {
                if (!ShouldSkipFragmentOutput(output, options))
                    continue;

                const std::string needle = "Output." + output.Name;

                size_t pos = 0;
                while ((pos = code.find(needle, pos)) != std::string::npos)
                {
                    size_t lineStart = code.rfind('\n', pos);
                    lineStart = lineStart == std::string::npos ? 0 : lineStart + 1;

                    size_t lineEnd = code.find('\n', pos);
                    lineEnd = lineEnd == std::string::npos ? code.size() : lineEnd + 1;

                    code.erase(lineStart, lineEnd - lineStart);
                    pos = lineStart;
                }
            }
        }

        static std::unordered_map<std::string, std::string> ParseArgs(const std::string& text)
        {
            std::unordered_map<std::string, std::string> result;

            std::stringstream stream(text);
            std::string item;

            while (std::getline(stream, item, ','))
            {
                const size_t eq = item.find('=');
                if (eq == std::string::npos)
                    continue;

                std::string key = Trim(item.substr(0, eq));
                std::string value = Trim(item.substr(eq + 1));

                if (!key.empty() && !value.empty())
                    result[key] = value;
            }

            return result;
        }

        static uint32_t UIntArg(
            const std::unordered_map<std::string, std::string>& args,
            const std::string& key,
            uint32_t fallback)
        {
            auto it = args.find(key);
            if (it == args.end())
                return fallback;

            return static_cast<uint32_t>(std::stoul(it->second));
        }

        static ShaderDataType ToShaderDataType(const std::string& type)
        {
            if (type == "float") return ShaderDataType::Float;
            if (type == "vec2")  return ShaderDataType::Float2;
            if (type == "vec3")  return ShaderDataType::Float3;
            if (type == "vec4")  return ShaderDataType::Float4;
            if (type == "mat3")  return ShaderDataType::Mat3;
            if (type == "mat4")  return ShaderDataType::Mat4;
            if (type == "int")   return ShaderDataType::Int;
            if (type == "ivec2") return ShaderDataType::Int2;
            if (type == "ivec3") return ShaderDataType::Int3;
            if (type == "ivec4") return ShaderDataType::Int4;
            if (type == "bool")  return ShaderDataType::Bool;

            return ShaderDataType::None;
        }

        static MaterialParameterType ToMaterialParameterType(const std::string& type)
        {
            if (type == "float") return MaterialParameterType::Float;
            if (type == "vec2")  return MaterialParameterType::Float2;
            if (type == "vec3")  return MaterialParameterType::Float3;
            if (type == "vec4")  return MaterialParameterType::Float4;
            if (type == "mat3")  return MaterialParameterType::Mat3;
            if (type == "mat4")  return MaterialParameterType::Mat4;
            if (type == "int")   return MaterialParameterType::Int;
            if (type == "ivec2") return MaterialParameterType::Int2;
            if (type == "ivec3") return MaterialParameterType::Int3;
            if (type == "ivec4") return MaterialParameterType::Int4;
            if (type == "bool")  return MaterialParameterType::Bool;

            return MaterialParameterType::None;
        }

        static void ParseFieldLines(const std::string& text, std::vector<Field>& fields)
        {
            std::istringstream stream(text);
            std::string line;

            while (std::getline(stream, line))
            {
                line = Trim(line);

                if (line.empty())
                    continue;

                if (line.back() == ';')
                    line.pop_back();

                std::istringstream lineStream(line);

                Field field{};

                std::string first;
                lineStream >> first;

                if (first == "flat")
                {
                    field.Flat = true;
                    lineStream >> field.Type >> field.Name;
                }
                else
                {
                    field.Type = first;
                    lineStream >> field.Name;
                }

                if (!field.Type.empty() && !field.Name.empty())
                    fields.push_back(field);
            }
        }

        static void RemoveRange(std::string& text, size_t begin, size_t endInclusive)
        {
            if (begin == std::string::npos || endInclusive == std::string::npos || endInclusive < begin)
                return;

            text.erase(begin, endInclusive - begin + 1);
        }

        static void ParseSectionBlocks(StageAST& stage, std::string& body)
        {
            while (true)
            {
                size_t input = body.find("input:");
                size_t output = body.find("output:");

                size_t pos = std::min(
                    input == std::string::npos ? body.size() : input,
                    output == std::string::npos ? body.size() : output);

                if (pos == body.size())
                    break;

                const bool isInput = pos == input;
                const size_t labelLength = isInput ? 6 : 7;
                const size_t contentStart = pos + labelLength;

                size_t nextInput = body.find("input:", contentStart);
                size_t nextOutput = body.find("output:", contentStart);
                size_t nextPublic = body.find("public:", contentStart);
                size_t nextPrivate = body.find("private:", contentStart);
                size_t nextMain = body.find("void main", contentStart);

                size_t end = body.size();

                for (size_t candidate : { nextInput, nextOutput, nextPublic, nextPrivate, nextMain })
                {
                    if (candidate != std::string::npos)
                        end = std::min(end, candidate);
                }

                std::string section = body.substr(contentStart, end - contentStart);

                if (isInput)
                    ParseFieldLines(section, stage.Inputs);
                else
                    ParseFieldLines(section, stage.Outputs);

                body.erase(pos, end - pos);
            }
        }

        static void ParseUniformBlocks(StageAST& stage, std::string& body)
        {
            while (true)
            {
                size_t pos = body.find("Uniform ");
                if (pos == std::string::npos)
                    break;

                size_t nameStart = pos + std::string("Uniform ").size();
                size_t parenOpen = body.find('(', nameStart);
                size_t parenClose = body.find(')', parenOpen);
                size_t braceOpen = body.find('{', parenClose);
                size_t braceClose = FindMatchingBrace(body, braceOpen);
                size_t semi = body.find(';', braceClose);

                if (parenOpen == std::string::npos ||
                    parenClose == std::string::npos ||
                    braceOpen == std::string::npos ||
                    braceClose == std::string::npos)
                {
                    break;
                }

                UniformBlock uniform{};
                uniform.Name = Trim(body.substr(nameStart, parenOpen - nameStart));

                auto args = ParseArgs(body.substr(parenOpen + 1, parenClose - parenOpen - 1));
                uniform.Set = UIntArg(args, "set", 0);
                uniform.Binding = UIntArg(args, "binding", 0);
                uniform.Body = Between(body, braceOpen, braceClose);

                stage.Uniforms.push_back(uniform);

                RemoveRange(body, pos, semi == std::string::npos ? braceClose : semi);
            }
        }

        static void ParseTextures(StageAST& stage, std::string& body)
        {
            std::istringstream stream(body);
            std::ostringstream kept;

            std::string line;

            while (std::getline(stream, line))
            {
                std::string trimmed = Trim(line);

                const bool isTexture =
                    StartsWith(trimmed, "Texture2D ") ||
                    StartsWith(trimmed, "Texture2DArray ");

                if (!isTexture)
                {
                    kept << line << '\n';
                    continue;
                }

                size_t typeEnd = trimmed.find(' ');
                size_t parenOpen = trimmed.find('(', typeEnd + 1);
                size_t parenClose = trimmed.find(')', parenOpen);

                if (typeEnd == std::string::npos ||
                    parenOpen == std::string::npos ||
                    parenClose == std::string::npos)
                {
                    kept << line << '\n';
                    continue;
                }

                TextureDecl texture{};
                texture.Type = Trim(trimmed.substr(0, typeEnd));
                texture.Name = Trim(trimmed.substr(typeEnd + 1, parenOpen - typeEnd - 1));

                auto args = ParseArgs(trimmed.substr(parenOpen + 1, parenClose - parenOpen - 1));

                texture.Set = UIntArg(args, "set", 0);
                texture.Binding = UIntArg(args, "binding", 0);
                texture.Count = UIntArg(args, "count", texture.Type == "Texture2DArray" ? 32 : 1);

                stage.Textures.push_back(texture);
            }

            body = kept.str();
        }

        static void StripAccessLabels(std::string& body)
        {
            ReplaceAll(body, "public:", "");
            ReplaceAll(body, "private:", "");
        }

        static bool ParseStage(
            const std::string& source,
            const std::string& name,
            StageKind kind,
            StageAST& outStage)
        {
            const std::string token = "stage " + name;

            size_t pos = source.find(token);
            if (pos == std::string::npos)
                return false;

            size_t open = source.find('{', pos);
            size_t close = FindMatchingBrace(source, open);

            if (open == std::string::npos || close == std::string::npos)
                return false;

            outStage.Kind = kind;
            outStage.Name = name;
            outStage.Code = Between(source, open, close);

            ParseSectionBlocks(outStage, outStage.Code);
            ParseUniformBlocks(outStage, outStage.Code);
            ParseTextures(outStage, outStage.Code);
            StripAccessLabels(outStage.Code);

            outStage.Code = Trim(outStage.Code);
            return true;
        }

        static std::string EmitHeader(const ShaderBSLCompileOptions& options)
        {
            if (options.Backend == RHIBackend::OpenGLES)
                return "#version 300 es\nprecision highp float;\nprecision highp int;\n\n";

            return "#version 450 core\n\n";
        }

        static std::string VaryingName(const std::string& name)
        {
            return "v_" + name;
        }

        static std::string FragmentOutputName(const std::string& name)
        {
            return "o_" + name;
        }

        static std::string UniformMemberName(const UniformBlock& uniform, const std::string& memberName)
        {
            return uniform.Name + "_" + memberName;
        }

        static std::string EmitUniform(const UniformBlock& uniform, const ShaderBSLCompileOptions& options)
        {
            std::ostringstream out;

            if (options.Backend == RHIBackend::OpenGLES)
            {
                out << "layout(std140) uniform " << uniform.Name << "\n";
            }
            else
            {
                out << "layout(std140, binding = " << uniform.Binding << ") uniform " << uniform.Name << "\n";
            }

            out << "{\n";

            std::istringstream stream(uniform.Body);
            std::string line;

            while (std::getline(stream, line))
            {
                std::string trimmed = Trim(line);

                if (trimmed.empty())
                    continue;

                if (trimmed.back() == ';')
                    trimmed.pop_back();

                std::istringstream lineStream(trimmed);

                std::string type;
                std::string name;

                lineStream >> type >> name;

                if (type.empty() || name.empty())
                    continue;

                out << "    "
                    << type
                    << " "
                    << UniformMemberName(uniform, name)
                    << ";\n";
            }

            out << "};\n\n";

            return out.str();
        }

        static std::string EmitTexture(const TextureDecl& texture, const ShaderBSLCompileOptions& options)
        {
            std::ostringstream out;

            const bool isArray = texture.Type == "Texture2DArray";

            if (options.Backend == RHIBackend::OpenGLES)
            {
                out << "uniform sampler2D " << texture.Name;

                if (isArray)
                    out << "[" << texture.Count << "]";

                out << ";\n";
            }
            else
            {
                out << "layout(binding = " << texture.Binding << ") uniform sampler2D "
                    << texture.Name;

                if (isArray)
                    out << "[" << texture.Count << "]";

                out << ";\n";
            }

            return out.str();
        }

        static void ApplyLanguageLowering(std::string& code, const StageAST& stage)
        {
            ReplaceAll(code, "Output.Position", "gl_Position");
            ReplaceAll(code, "Fragment.", "v_");
            ReplaceAll(code, "::", "_");

            if (stage.Kind == StageKind::Fragment)
            {
                for (const auto& output : stage.Outputs)
                    ReplaceAll(code, "Output." + output.Name, FragmentOutputName(output.Name));
            }
        }

        static void LowerFragmentInputReferences(std::string& code, const StageAST& stage)
        {
            if (stage.Kind != StageKind::Fragment)
                return;

            for (const auto& input : stage.Inputs)
            {
                ReplaceAll(code, input.Name, VaryingName(input.Name));
            }
        }

        static void LowerUniformReferences(std::string& code, const StageAST& stage)
        {
            for (const auto& uniform : stage.Uniforms)
            {
                std::istringstream stream(uniform.Body);
                std::string line;

                while (std::getline(stream, line))
                {
                    line = Trim(line);

                    if (line.empty())
                        continue;

                    if (line.back() == ';')
                        line.pop_back();

                    std::istringstream lineStream(line);

                    std::string type;
                    std::string memberName;

                    lineStream >> type >> memberName;

                    if (type.empty() || memberName.empty())
                        continue;

                    // Array declarations carry a length, uses carry an index.
                    if (const auto bracket = memberName.find('['); bracket != std::string::npos)
                        memberName.resize(bracket);
                    ReplaceAll(code, uniform.Name + "." + memberName, UniformMemberName(uniform, memberName));
                }
            }
        }

        static std::string EmitStage(const StageAST& stage, const ShaderBSLCompileOptions& options)
        {
            std::ostringstream out;

            out << EmitHeader(options);

            if (stage.Kind == StageKind::Vertex)
            {
                for (size_t i = 0; i < stage.Inputs.size(); ++i)
                {
                    out << "layout(location = " << i << ") in "
                        << stage.Inputs[i].Type << " "
                        << stage.Inputs[i].Name << ";\n";
                }

                out << "\n";

                for (size_t i = 0; i < stage.Outputs.size(); ++i)
                {
                    const char* flat = stage.Outputs[i].Flat ? "flat " : "";

                    if (options.Backend == RHIBackend::OpenGLES)
                    {
                        out << flat << "out "
                            << stage.Outputs[i].Type << " "
                            << VaryingName(stage.Outputs[i].Name) << ";\n";
                    }
                    else
                    {
                        out << "layout(location = " << i << ") "
                            << flat << "out "
                            << stage.Outputs[i].Type << " "
                            << VaryingName(stage.Outputs[i].Name) << ";\n";
                    }
                }
            }
            else if (stage.Kind == StageKind::Fragment)
            {
                for (const auto& input : stage.Inputs)
                {
                    const char* flat = input.Flat ? "flat " : "";

                    out << flat << "in "
                        << input.Type << " "
                        << VaryingName(input.Name) << ";\n";
                }

                out << "\n";

                uint32_t outputLocation = 0;

                for (const auto& output : stage.Outputs)
                {
                    if (ShouldSkipFragmentOutput(output, options))
                        continue;

                    out << "layout(location = " << outputLocation << ") out "
                        << output.Type << " "
                        << FragmentOutputName(output.Name) << ";\n";

                    outputLocation++;
                }
            }

            out << "\n";

            for (const auto& uniform : stage.Uniforms)
                out << EmitUniform(uniform, options);

            for (const auto& texture : stage.Textures)
                out << EmitTexture(texture, options);

            std::string code = stage.Code;

            RemoveSkippedFragmentOutputAssignments(code, stage, options);
            ApplyLanguageLowering(code, stage);
            LowerUniformReferences(code, stage);

            out << "\n";
            out << code;
            out << "\n";

            return out.str();
        }

        static void BuildReflection(
            const StageAST& vertex,
            const StageAST& fragment,
            ShaderReflection& reflection)
        {
            std::vector<VertexBufferLayout::Element> elements;

            for (const auto& input : vertex.Inputs)
            {
                ShaderDataType type = ToShaderDataType(input.Type);
                if (type != ShaderDataType::None)
                    elements.emplace_back(type, input.Name);
            }

            reflection.VertexLayout = VertexBufferLayout(elements);

            auto addUniforms = [&](const StageAST& stage)
                {
                    for (const auto& uniform : stage.Uniforms)
                        reflection.UniformBlocks.push_back({ uniform.Name, uniform.Binding });
                };

            addUniforms(vertex);
            addUniforms(fragment);

            for (const auto& texture : fragment.Textures)
            {
                reflection.MaterialLayout.Textures.push_back({
                    texture.Name,
                    texture.Binding,
                    texture.Count,
                    texture.Type == "Texture2DArray"
                    });
            }
        }
    }

    ShaderBSLCompileResult ShaderBSLCompiler::Compile(
        const std::string& source,
        const ShaderBSLCompileOptions& options)
    {
        ShaderBSLCompileResult result{};

        StageAST vertex{};
        StageAST fragment{};

        if (!ParseStage(source, "Vertex", StageKind::Vertex, vertex))
        {
            result.Error = "Missing stage Vertex block.";
            return result;
        }

        if (!ParseStage(source, "Fragment", StageKind::Fragment, fragment) &&
            !ParseStage(source, "Frag", StageKind::Fragment, fragment))
        {
            result.Error = "Missing stage Fragment block.";
            return result;
        }

        BuildReflection(vertex, fragment, result.Reflection);

        result.VertexSource = EmitStage(vertex, options);
        result.FragmentSource = EmitStage(fragment, options);
        result.Success = true;

        BOON_LOG(result.VertexSource);
        BOON_LOG(result.FragmentSource);

        return result;
    }
}