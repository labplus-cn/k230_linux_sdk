import time
import cv2
import numpy as np
import k230_display as lcd

lcd.init()
try:
    width, height = lcd.get_width(), lcd.get_height()
    print('LCD', width, height)
    rgb = np.zeros((height, width, 3), dtype=np.uint8)
    rgb[:] = (10, 23, 48)
    cv2.putText(rgb, 'LABPLUS 1956', (22, height // 2), cv2.FONT_HERSHEY_SIMPLEX,
                width / 450, (50, 240, 180), 2, cv2.LINE_AA)
    # The SDK rotates its landscape input clockwise for a portrait panel.
    canvas = cv2.rotate(rgb, cv2.ROTATE_90_COUNTERCLOCKWISE) if width < height else rgb
    lcd.show(canvas)
    print('Submitted', canvas.shape)
    cv2.imwrite('preview.jpg', cv2.cvtColor(rgb, cv2.COLOR_RGB2BGR))
    time.sleep(5)
finally:
    lcd.deinit()
