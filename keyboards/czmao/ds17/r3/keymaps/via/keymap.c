// ============================================================
//  CZMAO DS17 R3（右手版）· 三宏 v26
//
//  放置位置：
//    keyboards/czmao/ds17/r3/keymaps/via/keymap.c
//
//  ┌─────────────┬──────────────────┬──────────────────────────┐
//  │  1 号宏     │ NumLock + 9      │ 攻击键 C，CD 2 秒        │
//  │             │ NumLock + 3      │ 停止（全部宏）            │
//  │             │                  │ 12% 概率蓄力 0.7~1.6 秒   │
//  │             │                  │ 每 15~20 次挪一步，左右交替  │
//  ├─────────────┼──────────────────┼──────────────────────────┤
//  │  2 号宏     │ NumLock + 8      │ 攻击键 F，CD 1.5 秒      │
//  │             │ NumLock + 8      │ 再按一次停止              │
//  │             │                  │ 每 5~8 分钟挪一步         │
//  ├─────────────┼──────────────────┼──────────────────────────┤
//  │  3 号宏     │ NumLock + 7      │ 瞬移移动 + F 输出循环     │
//  │             │ NumLock + 7      │ 移动1次 + 打 F 3~6 秒     │
//  │             │                  │ 连续 10~14 轮后换方向     │
//  └─────────────┴──────────────────┴──────────────────────────┘
//
//  三个宏互斥：开一个会自动停掉另外的。
//  运行中按小键盘任何键 → 让路 0.5 秒，松手后自动恢复。
// ============================================================
#include QMK_KEYBOARD_H

/* ================= 键码 ================= */
enum my_keycodes {
    MACRO1_TOGGLE = SAFE_RANGE,  // NumLock + 9
    MACRO2_TOGGLE,               // NumLock + 8
    MACRO3_TOGGLE,               // NumLock + 7
    MACRO_STOP,                  // NumLock + 3，全部停
};

/* ===================== 随机 ===================== */
static uint32_t rng_state = 0x12345678u;

static uint16_t rnd16(void) {
    rng_state = rng_state * 1664525u + 1013904223u;
    return (uint16_t)(rng_state >> 16);
}

static uint32_t rand_range(uint32_t a, uint32_t b) {
    if (b <= a) return a;
    return a + (rnd16() % (b - a + 1));
}

/* ===================== 阶段 ===================== */
typedef enum {
    PH_WAIT = 0,   // 等下次施法
    PH_PRESS,      // 正按着攻击键
    PH_MOVE_WAIT,  // 等施法硬直结束再挪步
    PH_MOVE,       // 正在挪步（只走一个方向）
    PH_RECENTER,   // 回中补偿
} phase_t;

/* ===================== 宏结构 ===================== */
typedef struct {
    bool     on;
    uint16_t key;            // 攻击键
    uint32_t cd;             // 技能 CD
    uint8_t  fast_prob;      // "快反应"占比(%)
    uint32_t fast_min;       // 快反应延迟区间
    uint32_t fast_max;
    uint32_t slow_min;       // 慢反应延迟区间
    uint32_t slow_max;
    uint32_t press_min;      // 按下时长
    uint32_t press_max;
    uint8_t  charge_prob;    // 蓄力（长按）概率(%)
    uint32_t charge_min;     // 蓄力时长区间
    uint32_t charge_max;
    uint8_t  skip_prob;      // 漏一拍概率
    uint32_t skip_min;       // 漏拍时额外等待
    uint32_t skip_max;
    uint8_t  long_tail_prob; // 偶尔慢半拍的概率(%)
    uint32_t long_tail_min;
    uint32_t long_tail_max;
    bool     use_move;       // 是否插入挪步
    bool     move_by_time;   // true = 按时间触发，false = 按施法次数
    uint32_t move_time_min_s; // 时间模式下两次挪步的间隔（秒）
    uint32_t move_time_max_s;
    uint16_t move_every_min; // 每多少下挪一次
    uint16_t move_every_max;
    uint32_t move_ms_min;    // 单方向挪步时长
    uint32_t move_ms_max;
    /* 运行状态 */
    phase_t  phase;
    uint32_t until;
    uint32_t next_press;
    uint32_t press_start;
    uint16_t count;
    uint16_t move_target;
    uint32_t next_move_at;   // 时间模式：下次挪步的时刻
    uint32_t move_ms;
    uint16_t mv1;
    uint16_t mv2;
} macro_t;

/* ---- 1 号宏：C / 2 秒 CD / 带挪步 ---- */
static macro_t m1 = {
    .key = KC_C,
    .cd = 2000,                              // 技能 CD 2 秒
    .fast_prob = 80,                         // 80% 快反应
    .fast_min = 100, .fast_max = 200,        //   快：CD 后 100~200ms
    .slow_min = 200, .slow_max = 600,        //   慢：200~600ms
    .press_min = 120, .press_max = 320,
    .charge_prob = 12,                       // 12% 概率蓄力长按
    .charge_min = 700, .charge_max = 1600,   // 长按 0.7~1.6 秒
    .skip_prob = 4, .skip_min = 1200, .skip_max = 2600,
    .long_tail_prob = 5,                     // 5% 概率慢半拍
    .long_tail_min = 200, .long_tail_max = 500,
    .use_move = true,
    .move_every_min = 15, .move_every_max = 20,   // 每 15~20 次挪一次
    .move_ms_min = 60, .move_ms_max = 105,
};

/* ---- 2 号宏：F / 1.5 秒 CD / 每 5~8 分钟挪一步 ---- */
static macro_t m2 = {
    .key = KC_F,
    .cd = 1500,
    .fast_prob = 80,                         // 80% 快反应
    .fast_min = 30,  .fast_max = 150,        //   快：30~150ms
    .slow_min = 150, .slow_max = 1000,       //   慢：150~1000ms
    .press_min = 40,  .press_max = 90,
    .skip_prob = 3, .skip_min = 200, .skip_max = 500,
    .use_move = true,
    .move_by_time = true,
    .move_time_min_s = 300, .move_time_max_s = 480,  // 5~8 分钟挪一次
    .move_ms_min = 60, .move_ms_max = 105,   // 与 1 号宏相同
};

/* ===================== 全局 ===================== */
static uint32_t suspend_until = 0;
static bool     next_move_left = true;   // 奇数次往左，偶数次往右，逐次交替
static uint32_t pending_move_ms = 0;     // 上一方向未配对的时长，供下一次反方向等长使用

/* ---- 回中（无传感器，靠记账 + 偏置） ---- */
static uint16_t recenter_every   = 6;    // 每 6 次挪步检查一次账目
static uint32_t recenter_bias_ms = 4;    // 每次回中额外向右补的毫秒（抵消真实左漂）
static uint32_t recenter_max_ms  = 220;  // 单次回中最大时长
static bool     session_first_left = true;  // 本局第一步往哪边（逐局交替）
static int32_t  drift_ms         = 0;    // 估算横向偏移：+右 -左
static uint16_t moves_done       = 0;    // 自上次回中以来挪了几步
static uint32_t move_start_ts    = 0;
static uint16_t recenter_key     = KC_RIGHT;
static uint32_t recenter_ms      = 0;
static uint32_t recenter_start_ts = 0;

/* ===================== 通用动作 ===================== */
static void drift_add(uint32_t ms, bool is_left) {
    drift_ms += is_left ? -(int32_t)ms : (int32_t)ms;
}

static void m_release(macro_t *m) {
    uint32_t now = timer_read32();

    /* 挪步中途被打断：按已走时长记账，避免误差累积 */
    if (m->phase == PH_MOVE) {
        uint32_t elapsed = now - move_start_ts;
        if (elapsed > m->move_ms) elapsed = m->move_ms;
        drift_add(elapsed, m->mv1 == KC_LEFT);
        moves_done++;
        pending_move_ms = 0;          // 配对作废，下次重新配对
    } else if (m->phase == PH_RECENTER) {
        uint32_t elapsed = now - recenter_start_ts;
        if (elapsed > recenter_ms) elapsed = recenter_ms;
        drift_add(elapsed, recenter_key == KC_LEFT);
    }

    unregister_code(m->key);
    if (m->use_move) {
        unregister_code(KC_LEFT);
        unregister_code(KC_RIGHT);
    }
    m->phase = PH_WAIT;
}

static void m_stop(macro_t *m) {
    m_release(m);
    m->on = false;

    /* 关宏即清账：位置由使用者自己纠正，不再沿用旧估算 */
    drift_ms        = 0;
    moves_done      = 0;
    pending_move_ms = 0;
}

static void m_schedule(macro_t *m) {
    uint32_t base = m->press_start + m->cd;
    uint32_t delay;

    /* 双峰：大多数时候是"快反应"，少数是"慢反应" */
    if ((rnd16() % 100) < m->fast_prob) {
        delay = rand_range(m->fast_min, m->fast_max);
    } else {
        delay = rand_range(m->slow_min, m->slow_max);
    }

    if ((rnd16() % 100) < m->skip_prob) {
        delay += rand_range(m->skip_min, m->skip_max);
    } else if ((rnd16() % 100) < m->long_tail_prob) {
        delay += rand_range(m->long_tail_min, m->long_tail_max);
    }

    uint32_t next = base + delay;

    /* 蓄力长按时，下一次按下不能早于"松开之后" */
    uint32_t after_release = m->until + rand_range(60, 180);
    if (next < after_release) {
        next = after_release;
    }

    m->next_press = next;
    m->phase      = PH_WAIT;
}

static void m_press(macro_t *m) {
    register_code(m->key);
    m->press_start = timer_read32();

    uint32_t hold = rand_range(m->press_min, m->press_max);
    if (m->charge_prob && (rnd16() % 100) < m->charge_prob) {
        hold = rand_range(m->charge_min, m->charge_max);   // 蓄力长按
    }
    m->until = m->press_start + hold;
    m->phase = PH_PRESS;
}

/* 方案 B：一次挪步只走一个方向，左右逐次交替；
   相邻两次（左、右）严格等时长，保证位置回到原点 */
static void m_start_move(macro_t *m, uint32_t now) {
    if (pending_move_ms) {
        m->move_ms      = pending_move_ms;   // 与上一次反向的那步完全一致
        pending_move_ms = 0;
    } else {
        m->move_ms      = rand_range(m->move_ms_min, m->move_ms_max);
        pending_move_ms = m->move_ms;        // 留给下一次反方向
    }

    if (next_move_left) {
        m->mv1 = KC_LEFT;
    } else {
        m->mv1 = KC_RIGHT;
    }
    next_move_left = !next_move_left;   // 下一次换另一边

    register_code(m->mv1);
    move_start_ts = now;
    m->until      = now + m->move_ms;
    m->phase      = PH_MOVE;
}

/* 回中：把估算的偏移补回来，并额外向右补 recenter_bias_ms
   返回 true 表示真的执行了回中动作 */
static bool start_recenter(macro_t *m, uint32_t now) {
    int32_t corr = -drift_ms + (int32_t)recenter_bias_ms;

    if (corr > (int32_t)recenter_max_ms) corr = (int32_t)recenter_max_ms;
    if (corr < -(int32_t)recenter_max_ms) corr = -(int32_t)recenter_max_ms;

    recenter_ms = (uint32_t)(corr < 0 ? -corr : corr);

    drift_ms   = 0;
    moves_done = 0;

    if (recenter_ms < 15) return false;   // 偏差太小，不值得动

    recenter_key      = (corr < 0) ? KC_LEFT : KC_RIGHT;
    recenter_start_ts = now;
    register_code(recenter_key);
    m->until = now + recenter_ms;
    m->phase = PH_RECENTER;
    return true;
}

static void m3_stop(void);   /* 3 号宏，定义在后面 */

static void stop_all(void) {
    m_stop(&m1);
    m_stop(&m2);
    m3_stop();
}

static void start_macro(macro_t *m) {
    stop_all();
    m->on          = true;
    m->count       = 0;
    m->move_target = rand_range(m->move_every_min, m->move_every_max);
    suspend_until  = 0;

    /* 每次启动的第一次挪步方向逐局交替，抵消"开局先左"造成的累积偏移 */
    next_move_left = session_first_left;
    session_first_left = !session_first_left;

    /* 时间模式：从启动起算，45~60 分钟后第一次挪步 */
    m->next_move_at = timer_read32() + rand_range(m->move_time_min_s, m->move_time_max_s) * 1000UL;

    m_press(m);
}

/* ===================== 单个宏的主循环 ===================== */
static void m_scan(macro_t *m, uint32_t now) {
    if (!m->on) return;

    if (now < suspend_until) {
        m_release(m);
        return;
    }

    switch (m->phase) {
        case PH_PRESS:
            if (now >= m->until) {
                unregister_code(m->key);
                m->count++;

                bool want_move = false;
                if (m->use_move) {
                    want_move = m->move_by_time ? (now >= m->next_move_at)
                                                : (m->count >= m->move_target);
                }

                if (want_move) {
                    // 等硬直结束再挪步
                    m->until = m->press_start + m->cd + rand_range(40, 120);
                    m->phase = PH_MOVE_WAIT;
                } else {
                    m_schedule(m);
                }
            }
            break;

        case PH_MOVE_WAIT:
            if (now >= m->until) {
                m_start_move(m, now);
            }
            break;

        case PH_MOVE:
            if (now >= m->until) {
                unregister_code(m->mv1);
                drift_add(m->move_ms, m->mv1 == KC_LEFT);
                moves_done++;
                m->count       = 0;
                m->move_target = rand_range(m->move_every_min, m->move_every_max);
                m->next_move_at = now + rand_range(m->move_time_min_s, m->move_time_max_s) * 1000UL;

                /* 到次数了就回中一次，否则继续打 */
                if (m->use_move && moves_done >= recenter_every && start_recenter(m, now)) {
                    break;
                }
                m->next_press = now + rand_range(120, 350);
                m->phase      = PH_WAIT;
            }
            break;

        case PH_RECENTER:
            if (now >= m->until) {
                unregister_code(recenter_key);
                m->next_press = now + rand_range(100, 300);
                m->phase      = PH_WAIT;
            }
            break;

        case PH_WAIT:
        default:
            if (now >= m->next_press) {
                m_press(m);
            }
            break;
    }
}

/* ===================== 3 号宏：瞬移移动 + F 输出 ===================== */
/* 结构：
     【移动循环】按住方向键 → 按一下 D（瞬移）→ 全部松开
     【大循环】  移动循环 → 按住 F 输出 5~8 秒 → 松开
     连续做 5~7 个大循环后，方向反转（左 ↔ 右），再继续 5~7 个。
*/
typedef enum {
    M3_OFF = 0,
    M3_MOVE_HOLD,   // 按住方向键，等待按 D
    M3_D_HOLD,      // 正按着 D
    M3_MOVE_GAP,    // 移动完成后松手停顿
    M3_F_HOLD,      // 按住 F 输出中
    M3_F_GAP,       // F 松开后的停顿
    M3_SWITCH_GAP,  // 换方向前的停顿
} m3_phase_t;

static m3_phase_t m3_phase          = M3_OFF;
static bool       m3_left           = true;
static uint32_t   m3_until          = 0;
static uint8_t    m3_big_count      = 0;   // 当前方向已做了几个大循环
static uint8_t    m3_big_target     = 5;   // 本轮目标 5~7 个
static bool       m3_paused         = false;
static bool       m3_next_start_left = true;  // 跨启动轮流左/右

static uint8_t m3_big_cycles(void) {
    return (uint8_t)rand_range(10, 14);   // 每个方向做 10~14 个大循环
}

/* F 按住时长：双峰，3~6 秒 */
static uint32_t m3_f_hold(void) {
    return ((rnd16() % 100) < 80) ? rand_range(3000, 4500) : rand_range(4500, 6000);
}

/* 按住方向键多久再瞬移：多数短促，偶尔拖一点 */
static uint32_t m3_move_hold(void) {
    return ((rnd16() % 100) < 80) ? rand_range(150, 300) : rand_range(300, 550);
}

/* D 按下时长：多数短，偶尔按久一点 */
static uint32_t m3_d_hold(void) {
    return ((rnd16() % 100) < 70) ? rand_range(60, 110) : rand_range(110, 200);
}

/* 移动后的停顿 */
static uint32_t m3_move_gap(void) {
    return ((rnd16() % 100) < 75) ? rand_range(150, 400) : rand_range(400, 800);
}

/* F 松开后的停顿 */
static uint32_t m3_f_gap(void) {
    return ((rnd16() % 100) < 75) ? rand_range(300, 700) : rand_range(700, 1500);
}

static void m3_release_all(void) {
    unregister_code(KC_LEFT);
    unregister_code(KC_RIGHT);
    unregister_code(KC_F);
    unregister_code(KC_D);
}

static void m3_stop(void) {
    m3_release_all();
    m3_phase  = M3_OFF;
    m3_paused = false;
}

/* 开始一次移动循环：先按住方向键 */
static void m3_begin_move(uint32_t now) {
    register_code(m3_left ? KC_LEFT : KC_RIGHT);
    m3_until = now + m3_move_hold();   // 先走一小段，再瞬移
    m3_phase = M3_MOVE_HOLD;
}

/* 进入下一个大循环
   —— 6% 概率这次"偷懒"不移动，直接准备输出（更像人偶尔的停顿） */
static void m3_next_cycle(uint32_t now) {
    if ((rnd16() % 100) < 6) {
        m3_until = now + rand_range(200, 600);
        m3_phase = M3_MOVE_GAP;      // 跳过移动，直接去输出
        return;
    }
    m3_begin_move(now);
}

static void m3_start(void) {
    stop_all();

    uint32_t now = timer_read32();
    m3_paused    = false;
    m3_left      = m3_next_start_left;
    m3_next_start_left = !m3_next_start_left;
    m3_big_count  = 0;
    m3_big_target = m3_big_cycles();

    m3_begin_move(now);
    suspend_until = 0;
}

static void m3_scan(uint32_t now) {
    if (m3_phase == M3_OFF) return;

    /* 用户在用键盘 → 让路，并从下一个大循环重新开始 */
    if (now < suspend_until) {
        m3_release_all();
        m3_paused = true;
        return;
    }
    if (m3_paused) {
        m3_paused     = false;
        m3_big_count  = 0;
        m3_big_target = m3_big_cycles();
        m3_begin_move(now);
        return;
    }

    switch (m3_phase) {
        case M3_MOVE_HOLD:
            /* 方向按住一小段后，点一下 D 瞬移 */
            if (now >= m3_until) {
                register_code(KC_D);
                m3_until = now + m3_d_hold();
                m3_phase = M3_D_HOLD;
            }
            break;

        case M3_D_HOLD:
            /* 松开 D 和方向键 —— 一个移动循环结束 */
            if (now >= m3_until) {
                unregister_code(KC_D);
                unregister_code(KC_LEFT);
                unregister_code(KC_RIGHT);
                m3_until = now + m3_move_gap();
                m3_phase = M3_MOVE_GAP;
            }
            break;

        case M3_MOVE_GAP:
            /* 停一下，开始按 F 输出 */
            if (now >= m3_until) {
                register_code(KC_F);
                m3_until = now + m3_f_hold();
                m3_phase = M3_F_HOLD;
            }
            break;

        case M3_F_HOLD:
            /* 输出满 5~8 秒后松开，一个大循环结束 */
            if (now >= m3_until) {
                unregister_code(KC_F);
                m3_big_count++;
                m3_until = now + m3_f_gap();
                m3_phase = M3_F_GAP;
            }
            break;

        case M3_F_GAP:
            if (now >= m3_until) {
                if (m3_big_count >= m3_big_target) {
                    /* 够数了：换方向，停一会儿再开始（20% 多停一会儿） */
                    m3_big_count  = 0;
                    m3_big_target = m3_big_cycles();
                    m3_left       = !m3_left;
                    m3_until      = now + rand_range(400, 900);
                    if ((rnd16() % 100) < 20) {
                        m3_until += rand_range(700, 1800);
                    }
                    m3_phase      = M3_SWITCH_GAP;
                } else {
                    m3_next_cycle(now);
                }
            }
            break;

        case M3_SWITCH_GAP:
            if (now >= m3_until) {
                m3_next_cycle(now);
            }
            break;

        default:
            m3_phase = M3_OFF;
            break;
    }
}

/* ===================== 主循环 ===================== */
void matrix_scan_user(void) {
    uint32_t now = timer_read32();
    m_scan(&m1, now);
    m_scan(&m2, now);
    m3_scan(now);
}

/* ===================== 键位表 ===================== */
/* FN 层改动：
     P8（8）: KC_UP    -> MACRO2_TOGGLE
     P9（9）: KC_TRNS  -> MACRO1_TOGGLE
     P3（3）: KC_TRNS  -> MACRO_STOP（两个都停）        */
const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    [0] = LAYOUT_numberpad_5x4(
        LT(1,KC_NUM), KC_PSLS, KC_PAST, KC_PMNS,
        LT(7,KC_P7),  KC_P8,   KC_P9,
        LT(4,KC_P4),  LT(5,KC_P5), LT(6,KC_P6), KC_PPLS,
        LT(1,KC_P1),  LT(2,KC_P2), LT(3,KC_P3),
        KC_P0,                  KC_PDOT, KC_PENT
    ),
    [1] = LAYOUT_numberpad_5x4(
        KC_TRNS, KC_NUM,  MO(2),   KC_CALC,
        MACRO3_TOGGLE, MACRO2_TOGGLE, MACRO1_TOGGLE,
        KC_LEFT, KC_TRNS, KC_RGHT, KC_TRNS,
        KC_END,  KC_DOWN, MACRO_STOP,
        KC_LSFT,          KC_RSFT, KC_N
    ),
    [2] = LAYOUT_numberpad_5x4(
        KC_TRNS, KC_TRNS, KC_TRNS, RM_VALU,
        RM_TOGG, RM_SATU, KC_TRNS,
        RM_HUED, EE_CLR,  RM_HUEU, RM_VALD,
        KC_TRNS, RM_SATD, KC_TRNS,
        RM_NEXT,          KC_TRNS, KC_TRNS
    ),
    [3] = LAYOUT_numberpad_5x4(
        KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS,          KC_TRNS, KC_TRNS
    ),
    [4] = LAYOUT_numberpad_5x4(
        KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS,          KC_TRNS, KC_TRNS
    ),
    [5] = LAYOUT_numberpad_5x4(
        KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS,          KC_TRNS, KC_TRNS
    ),
    [6] = LAYOUT_numberpad_5x4(
        KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS,          KC_TRNS, KC_TRNS
    ),
    [7] = LAYOUT_numberpad_5x4(
        KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS,          KC_TRNS, EE_CLR
    )
};

/* ===================== 开关与让路 ===================== */
bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    if (record->event.pressed) {
        if (keycode == MACRO1_TOGGLE) {
            if (m1.on) {
                m_stop(&m1);
            } else {
                start_macro(&m1);
            }
            suspend_until = timer_read32() + 200;
            return false;
        }
        if (keycode == MACRO2_TOGGLE) {
            if (m2.on) {
                m_stop(&m2);
            } else {
                start_macro(&m2);
            }
            suspend_until = timer_read32() + 200;
            return false;
        }
        if (keycode == MACRO3_TOGGLE) {
            if (m3_phase != M3_OFF) {
                m3_stop();
            } else {
                m3_start();
            }
            suspend_until = timer_read32() + 200;
            return false;
        }
        if (keycode == MACRO_STOP) {
            stop_all();
            suspend_until = timer_read32() + 200;
            return false;
        }
        if (m1.on || m2.on || m3_phase != M3_OFF) {
            m_release(&m1);
            m_release(&m2);
            m3_release_all();
            m3_paused     = true;
            suspend_until = timer_read32() + 500;
        }
    } else if ((m1.on || m2.on) && suspend_until && timer_read32() >= suspend_until) {
        suspend_until = 0;
        if (m1.on) {
            m1.next_press = timer_read32() + rand_range(150, 500);
            m1.phase      = PH_WAIT;
        }
        if (m2.on) {
            m2.next_press = timer_read32() + rand_range(150, 500);
            m2.phase      = PH_WAIT;
        }
    }
    return true;
}

/* ===================== RGB 指示 ===================== */
bool rgb_matrix_indicators_user(void) {
    uint8_t layer = get_highest_layer(layer_state | default_layer_state);

    if (layer) {
        for (uint8_t i = 0; i < RGB_MATRIX_LED_COUNT; i++) {
            switch (layer) {
                case 7: rgb_matrix_set_color(i, RGB_PURPLE); break;
                case 6: rgb_matrix_set_color(i, RGB_WHITE);  break;
                case 5: rgb_matrix_set_color(i, RGB_YELLOW); break;
                case 4: rgb_matrix_set_color(i, RGB_PINK);   break;
                case 3: rgb_matrix_set_color(i, RGB_BLUE);   break;
                case 2: rgb_matrix_set_color(i, RGB_GREEN);  break;
                case 1: rgb_matrix_set_color(i, RGB_RED);    break;
                default: break;
            }
        }
    }

    if (host_keyboard_led_state().num_lock) {
        rgb_matrix_set_color(0, 255, 255, 255);
    }

    if (m1.on || m2.on || m3_phase != M3_OFF) {
        for (uint8_t i = 0; i < RGB_MATRIX_LED_COUNT; i++) {
            rgb_matrix_set_color(i, 60, 25, 0);
        }
    }
    return true;
}
