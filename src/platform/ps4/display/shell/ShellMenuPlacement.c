#include "ShellMenuPlacement.h"

static const float CanvasWidth = 1920.0f;
static const float CanvasHeight = 1080.0f;
static const float PanelWidth = 760.0f;
static const float PanelHeight = 610.0f;
static const float PanelVerticalOffset = 100.0f;
static const float MinimumPanelTop = 12.0f;

int shell_menu_placement_for_root(float rootWidth, float rootHeight, float *canvasX, float *canvasY) {
    if (!canvasX || !canvasY || !(rootWidth >= CanvasWidth && rootWidth <= 3840.0f) || !(rootHeight >= CanvasHeight && rootHeight <= 2160.0f)) return 0;
    const float sourcePanelLeft = (CanvasWidth - PanelWidth) * 0.5f;
    const float sourceCenteredPanelTop = (CanvasHeight - PanelHeight) * 0.5f - PanelVerticalOffset;
    const float sourcePanelTop = sourceCenteredPanelTop < MinimumPanelTop ? MinimumPanelTop : sourceCenteredPanelTop;
    const float targetPanelLeft = (rootWidth - PanelWidth) * 0.5f;
    const float centeredPanelTop = (rootHeight - PanelHeight) * 0.5f - PanelVerticalOffset;
    const float targetPanelTop = centeredPanelTop < MinimumPanelTop ? MinimumPanelTop : centeredPanelTop;
    *canvasX = targetPanelLeft - sourcePanelLeft;
    *canvasY = targetPanelTop - sourcePanelTop;
    return 1;
}
