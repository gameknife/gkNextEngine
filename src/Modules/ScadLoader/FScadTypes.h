#pragma once

// ============================================================================
// FScadTypes.h - Shared data model for the OpenSCAD (.scad) loader.
//
// Layering (single direction): Loader -> Geometry -> Evaluator -> Parser ->
// Lexer -> Types. This header only holds plain data: load options, the runtime
// Value variant, and the AST node definitions produced by the parser.
//
// All numeric evaluation uses double (matching OpenSCAD). Coordinates stay in
// native SCAD space (right-handed, Z-up) until the loader bakes them into the
// engine (right-handed, Y-up) via a -90 deg rotation about X.
// ============================================================================

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace Assets
{
    // Public options for the SCAD loader. Mirrors LDrawLoadOptions style.
    struct ScadLoadOptions
    {
        // Uniform world scale applied on top of the Z-up -> Y-up conversion.
        // Default 1.0: the sample treats "1 unit ~= 1 meter".
        float scadToWorldScale = 1.0f;

        // Append a neutral display floor under the model.
        bool addFloor = false;

        // Max module/function call recursion depth (guards runaway recursion).
        int maxRecursionDepth = 200;

        // Vertex-normal smoothing threshold. Adjacent faces within this dihedral
        // angle share a smoothed normal (curved primitives); sharper edges stay
        // faceted. 0 => flat shading.
        float smoothAngleDegrees = 35.0f;

        // Evaluate independent top-level instances on worker threads. Off is
        // the single-threaded path, kept as the A/B for any suspicion that a
        // scene evaluates differently in parallel (it must not: the parallel
        // path is deterministic, see ScadEvaluator::RunScene).
        bool parallelTopLevel = true;
    };

    namespace Scad
    {
        inline constexpr double kPi = 3.14159265358979323846;
        inline constexpr double kDeg2Rad = kPi / 180.0;

        // ------------------------------------------------------------------
        // Normal shaping a subtree asks for (gk_crease / gk_puff_normals).
        // Geometry carries it from the evaluator to whoever computes vertex
        // normals; the default value means "loader default, no puff".
        // ------------------------------------------------------------------
        struct ScadShading
        {
            // Smoothing threshold for this geometry; < 0 keeps the loader's
            // default (ScadLoadOptions::smoothAngleDegrees), 0 is flat shading.
            float smoothAngleDegrees = -1.0f;
            // gk_puff_normals: bend normals toward the direction from the
            // blob's centre, so a cluster of spheres shades as one volume.
            bool puff = false;
            glm::dvec3 puffCenter = glm::dvec3(0.0); // same space as the tris it applies to
            double puffRadius = 0.0;
            float puffStrength = 0.0f;
            float puffUpBias = 0.0f;
            // gk_ao: baked vertex occlusion strength (cavity) and wall-foot darkening;
            // < 0 keeps the loader default.
            float aoStrength = -1.0f;
            float aoGround = -1.0f;

            bool IsDefault() const
            {
                return smoothAngleDegrees < 0.0f && !puff && aoStrength < 0.0f && aoGround < 0.0f;
            }
        };

        // A run of triangles in a mesh bucket that does not use the default
        // shading. Buckets merge geometry by material only, so one bucket can
        // hold several spans (a flattened forest: one puff per crown).
        struct ScadNormalSpan
        {
            uint32_t firstTri = 0;
            uint32_t triCount = 0;
            ScadShading shading;
        };

        inline void AppendNormalSpan(std::vector<ScadNormalSpan>& spans, size_t firstTri, size_t triCount,
                                     const ScadShading& shading)
        {
            if (triCount == 0 || shading.IsDefault())
            {
                return;
            }
            spans.push_back({static_cast<uint32_t>(firstTri), static_cast<uint32_t>(triCount), shading});
        }

        // Appends `normals` (or, when they are not one per corner, `count` zero
        // "compute this corner" entries) to a bucket's authored-normal channel,
        // which runs parallel to its tris; channelTarget is the tris size before
        // this append. A bucket that never receives an authored normal keeps an
        // empty channel.
        inline void AppendAuthoredNormals(std::vector<glm::dvec3>& channel, size_t channelTarget, size_t count,
                                          const std::vector<glm::dvec3>& normals)
        {
            const bool authored = count > 0 && normals.size() == count;
            if (!authored && channel.empty())
            {
                return;
            }
            channel.resize(channelTarget, glm::dvec3(0.0)); // back-fill earlier geometry
            if (authored)
            {
                channel.insert(channel.end(), normals.begin(), normals.end());
            }
            else
            {
                channel.resize(channelTarget + count, glm::dvec3(0.0));
            }
        }

        // ------------------------------------------------------------------
        // Value: the runtime variant used during evaluation.
        // ------------------------------------------------------------------
        struct Value
        {
            enum class Type
            {
                Undef,
                Number,
                Bool,
                Str,
                Vec,
                Range
            };

            Type type = Type::Undef;
            double num = 0.0;
            bool boolean = false;
            std::string str;
            // Evaluator-local immutable value identity. Copies retain it so
            // expensive native decoders can memoize by provenance. Values
            // created outside the evaluator leave it at zero and use the
            // canonical fallback path.
            uint64_t cacheIdentity = 0;
            double rangeBegin = 0.0;
            double rangeStep = 1.0;
            double rangeEnd = 0.0;

            static Value MakeNumber(double v)
            {
                Value r;
                r.type = Type::Number;
                r.num = v;
                return r;
            }
            static Value MakeBool(bool v)
            {
                Value r;
                r.type = Type::Bool;
                r.boolean = v;
                return r;
            }
            static Value MakeStr(std::string v)
            {
                Value r;
                r.type = Type::Str;
                r.str = std::move(v);
                return r;
            }
            static Value MakeVec(std::vector<Value> v)
            {
                Value r;
                r.type = Type::Vec;
                r.elements_ = std::make_shared<const std::vector<Value>>(std::move(v));
                return r;
            }
            static Value MakeRange(double b, double s, double e)
            {
                Value r;
                r.type = Type::Range;
                r.rangeBegin = b;
                r.rangeStep = s;
                r.rangeEnd = e;
                return r;
            }

            // SCAD vectors are immutable. Passing a terrain specification or a
            // scatter list to a module shares the underlying data.
            const std::vector<Value>& Elements() const
            {
                static const std::vector<Value> empty;
                return elements_ ? *elements_ : empty;
            }

            bool IsNumber() const { return type == Type::Number; }
            bool IsVec() const { return type == Type::Vec; }

            bool IsTruthy() const;
            double AsNumber(double fallback = 0.0) const;
            // Reads a vec2/vec3/vec4-like value into out (missing components stay as provided).
            bool AsVec3(glm::dvec3& out) const;
            bool AsVec4(glm::dvec4& out) const;

        private:
            std::shared_ptr<const std::vector<Value>> elements_;
        };

        // ------------------------------------------------------------------
        // Expressions
        // ------------------------------------------------------------------
        enum class ExprKind
        {
            Number,
            Bool,
            Str,
            Undef,
            VectorLit,
            RangeLit, // list[0]=begin, (optional list[1]=step), last=end
            Ident,    // str = name
            Index,    // list[0]=base, list[1]=index
            Member,   // list[0]=base, str = member name (x/y/z)
            Unary,    // str = op ("-","!"), list[0]=operand
            Binary,   // str = op, list[0]=lhs, list[1]=rhs
            Cond,     // list[0]=cond, list[1]=then, list[2]=else
            Call,     // str = callee name, args = arguments
            // List-comprehension elements (only valid inside a VectorLit element list)
            CompFor,  // args = loop bindings, list[0] = body element
            CompLet,  // args = let bindings, list[0] = body element
            CompIf,   // list[0]=cond, list[1]=then element, list[2]=else element (optional)
            CompEach  // list[0] = expr evaluating to a vector to splice in
        };

        struct Expr;
        using ExprPtr = std::shared_ptr<Expr>;

        struct CallArg
        {
            std::string name; // empty => positional
            ExprPtr value;
        };

        struct Expr
        {
            ExprKind kind = ExprKind::Undef;
            int line = 0;

            double num = 0.0;
            bool boolean = false;
            std::string str; // ident name / string literal / operator / callee / member

            std::vector<ExprPtr> list; // sub-expressions (see ExprKind notes)
            std::vector<CallArg> args; // for Call
        };

        // ------------------------------------------------------------------
        // Statements
        // ------------------------------------------------------------------
        struct Stmt;
        using StmtPtr = std::shared_ptr<Stmt>;
        using Scope = std::vector<StmtPtr>;

        struct Param
        {
            std::string name;
            ExprPtr defaultValue; // may be null
        };

        enum class StmtKind
        {
            Assign,      // name = value;
            ModuleDef,   // module name(params) body
            FunctionDef, // function name(params) = value;
            Instance     // name(args) children   (builtins, control flow, user modules)
        };

        struct Stmt
        {
            StmtKind kind = StmtKind::Instance;
            int line = 0;
            // Byte offset of the statement's first non-modifier token in the
            // source file. This is an unambiguous placement identity for a
            // module call, including multiple calls on one source line.
            size_t sourceOffset = 0;

            std::string name;  // assign target / def name / instance (module/builtin/control) name
            ExprPtr value;     // assign value / function body

            std::vector<Param> params; // module/function params
            Scope body;                // module body

            std::vector<CallArg> args;  // instance args
            Scope children;             // instance children (then-branch for "if")
            Scope elseChildren;         // else-branch for "if"
            std::string modifiers;      // any of '*','!','#','%'
        };
    } // namespace Scad
} // namespace Assets
