# ##parameter   #|  IMPEDANCE  |  SPEED  |  POSITION  |
# float64 p1    #|  p_des      |  v_des  |  p_des     |
# float64 p2    #|  v_des      |  Vkp    |  Vkp       |
# float64 p3    #|  kp         |  -      |  kp        |
# float64 p4    #|  kd         |  -      |  kd        |
# float64 p5    #|  t_ff       |  Vki    |  Vki       |
# int32 mode    #|  0          |  1      |  2         |
# int32 id      #|  X          |  X      |  X         | ## chassis motor id: 1：front motor/2：left rear motor/3：right rear motor

## parameter    #|  IMPEDANCE  |  SPEED  |  POSITION  |
float64[] p_des   #|  p1         |  -      |  p1        | ## -12.5f ~ 12.5f
float64[] v_des   #|  p2         |  p1     |  -         | ## -14.0f ~ 14.0f
float64[] p_kp    #|  p3         |  -      |  p3        | ## 0.0f ~ 500.0f
float64[] p_kd    #|  p4         |  -      |  p4        | ## 0.0f ~ 100.0f
float64[] v_kp    #|  -          |  p2     |  p2        |
float64[] v_ki    #|  -          |  p5     |  p5        |
float64[] t_ff    #|  p5         |  -      |  -         | ## -200.0f ~ 200.0f
#int32[] mode      #|  0          |  1      |  2         | ## 0: IMPEDANCE 1: SPEED 2: POSITION
int32[] id        #|  X          |  X      |  X         | ## chassis motor id: 1：front motor/2：left rear motor/3：right rear motor
  