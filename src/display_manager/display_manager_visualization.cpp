#include "display_manager.h"

#include <PNGdec.h>

#include "images/base.h"
#include "images/door_fl.h"
#include "images/door_fr.h"
#include "images/door_rl.h"
#include "images/door_rr.h"
#include "images/hood.h"
#include "images/trunk.h"

namespace
{
    constexpr int MAX_IMAGE_WIDTH = 120;

    TFT_eSPI *tft_ptr = nullptr;
    PNG png;
    int16_t png_xpos = 0;
    int16_t png_ypos = 0;

    int pngDraw(PNGDRAW *pDraw)
    {
        uint16_t lineBuffer[MAX_IMAGE_WIDTH];
        uint8_t maskBuffer[1 + MAX_IMAGE_WIDTH / 8];

        png.getLineAsRGB565(pDraw, lineBuffer, PNG_RGB565_BIG_ENDIAN, 0xffffffff);

        if (png.getAlphaMask(pDraw, maskBuffer, 255))
        {
            tft_ptr->pushMaskedImage(png_xpos, png_ypos + pDraw->y, pDraw->iWidth, 1, lineBuffer, maskBuffer);
        }
        return 1;
    }
} // namespace

void DisplayManager::drawCarVisualization(VehicleData &data)
{
    // Draw car with door overlays at center of screen.
    const int carX = 102;
    const int carY = 123;

    bool needsRedraw = (data.door_driver != last_door_driver ||
                        data.door_passenger != last_door_passenger ||
                        data.door_rear_left != last_door_rear_left ||
                        data.door_rear_right != last_door_rear_right ||
                        data.door_hood != last_door_hood ||
                        data.door_trunk != last_door_trunk);

    if (!needsRedraw)
    {
        return;
    }

    tft_ptr = &tft;
    png_xpos = carX;
    png_ypos = carY;

    tft.startWrite();

    int16_t rc = png.openFLASH((uint8_t *)base, sizeof(base), pngDraw);
    if (rc == PNG_SUCCESS)
    {
        png.decode(NULL, 0);
    }

    if (data.door_driver)
    {
        rc = png.openFLASH((uint8_t *)door_fl, sizeof(door_fl), pngDraw);
        if (rc == PNG_SUCCESS)
        {
            png.decode(NULL, 0);
        }
    }

    if (data.door_passenger)
    {
        rc = png.openFLASH((uint8_t *)door_fr, sizeof(door_fr), pngDraw);
        if (rc == PNG_SUCCESS)
        {
            png.decode(NULL, 0);
        }
    }

    if (data.door_rear_left)
    {
        rc = png.openFLASH((uint8_t *)door_rl, sizeof(door_rl), pngDraw);
        if (rc == PNG_SUCCESS)
        {
            png.decode(NULL, 0);
        }
    }

    if (data.door_rear_right)
    {
        rc = png.openFLASH((uint8_t *)door_rr, sizeof(door_rr), pngDraw);
        if (rc == PNG_SUCCESS)
        {
            png.decode(NULL, 0);
        }
    }

    if (data.door_hood)
    {
        rc = png.openFLASH((uint8_t *)hood, sizeof(hood), pngDraw);
        if (rc == PNG_SUCCESS)
        {
            png.decode(NULL, 0);
        }
    }

    if (data.door_trunk)
    {
        rc = png.openFLASH((uint8_t *)trunk, sizeof(trunk), pngDraw);
        if (rc == PNG_SUCCESS)
        {
            png.decode(NULL, 0);
        }
    }

    tft.endWrite();

    last_door_driver = data.door_driver;
    last_door_passenger = data.door_passenger;
    last_door_rear_left = data.door_rear_left;
    last_door_rear_right = data.door_rear_right;
    last_door_hood = data.door_hood;
    last_door_trunk = data.door_trunk;
}