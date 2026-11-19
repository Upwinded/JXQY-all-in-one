#pragma once
#include "../../Types/ElementTypes.h"
#include <optional>

struct NPCSpatialFootprint
{
    std::optional<Point> occupiedPosition;
    std::optional<Point> reservedPosition;
};

struct NPCMotionSubmission
{
    Point position = {0, 0};
    PointEx offset = {0.0f, 0.0f};
    std::optional<Point> reservedPosition;
};

enum class NPCRelocationReason
{
    ScriptPlayerPosition,
    ScriptNPCPosition,
    PartnerRegroup,
    EditorStart
};

enum class DisplacementContinuity
{
    Continuous,
    Discontinuous
};
