#include <unity.h>
#include "RuleEngine.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

// Тест 1: Вологість > 65% з гістерезисом 5%
void test_humidity_hysteresis(void) {
    RelayRule rule;
    memset(&rule, 0, sizeof(rule));
    rule.id = 0;
    rule.enabled = true;
    rule.targetRelayId = 0;
    rule.priority = 50;
    rule.src1Type = SRC_HUMIDITY;
    rule.src1Index = 0;
    rule.op1 = OP_GT;
    rule.val1 = 65.0f;
    rule.hysteresis1 = 5.0f;
    rule.actionOnMatch = ACTION_REQUEST_ON;
    rule.actionOnElse = ELSE_OFF;

    RuleEvalContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.dhtValid = true;
    ctx.humidity = 70.0f;  // > 65 → ON

    bool toggle;
    ModuleDecision d = evaluateRule(rule, ctx, toggle);
    TEST_ASSERT_EQUAL(ACTION_REQUEST_ON, d.action);

    // 62% — утримує (65-5=60, 62>60)
    ctx.humidity = 62.0f;
    d = evaluateRule(rule, ctx, toggle);
    TEST_ASSERT_EQUAL(ACTION_REQUEST_ON, d.action);

    // 59% — вимикає (59 < 60)
    ctx.humidity = 59.0f;
    d = evaluateRule(rule, ctx, toggle);
    TEST_ASSERT_EQUAL(ACTION_REQUEST_OFF, d.action);
}

// Тест 2: Кнопка без фіксації LATCH + RISING_EDGE + toggle
void test_latch_rising_edge_toggle(void) {
    RelayRule rule;
    memset(&rule, 0, sizeof(rule));
    rule.id = 0;
    rule.enabled = true;
    rule.targetRelayId = 0;
    rule.priority = 50;
    rule.src1Type = SRC_INPUT_VAL;
    rule.src1Index = 0;
    rule.op1 = OP_RISING_EDGE;
    rule.toggleTargetOnEdge = true;

    InputChannel inputs[1];
    memset(inputs, 0, sizeof(inputs));
    inputs[0].id = 0;
    inputs[0].mode = IN_DIGITAL_LATCH;
    inputs[0].currentValue = 0.0f;

    RuleEvalContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.inputs = inputs;
    ctx.inputCount = 1;

    bool toggle;
    // Перший виклик: value=0, prev=false → no edge
    ModuleDecision d = evaluateRule(rule, ctx, toggle);
    TEST_ASSERT_FALSE(toggle);
    TEST_ASSERT_EQUAL(ACTION_NEUTRAL, d.action);

    // value=1, prev=false → RISING EDGE → toggle!
    inputs[0].currentValue = 1.0f;
    d = evaluateRule(rule, ctx, toggle);
    TEST_ASSERT_TRUE(toggle);
    TEST_ASSERT_EQUAL(ACTION_NEUTRAL, d.action);

    // value=1, prev=true → no edge
    d = evaluateRule(rule, ctx, toggle);
    TEST_ASSERT_FALSE(toggle);
}

// Тест 3: Аналоговий поріг OP_BETWEEN [600..900]
void test_analog_between(void) {
    RelayRule rule;
    memset(&rule, 0, sizeof(rule));
    rule.id = 0;
    rule.enabled = true;
    rule.targetRelayId = 0;
    rule.priority = 50;
    rule.src1Type = SRC_INPUT_VAL;
    rule.src1Index = 0;
    rule.op1 = OP_BETWEEN;
    rule.val1 = 600.0f;
    rule.val1High = 900.0f;
    rule.actionOnMatch = ACTION_REQUEST_ON;
    rule.actionOnElse = ELSE_OFF;

    InputChannel inputs[1];
    memset(inputs, 0, sizeof(inputs));
    inputs[0].id = 0;
    inputs[0].mode = IN_ANALOG_RAW;

    RuleEvalContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.inputs = inputs;
    ctx.inputCount = 1;

    bool toggle;

    // 500 — поза діапазоном → OFF
    inputs[0].currentValue = 500.0f;
    ModuleDecision d = evaluateRule(rule, ctx, toggle);
    TEST_ASSERT_EQUAL(ACTION_REQUEST_OFF, d.action);

    // 750 — в діапазоні → ON
    inputs[0].currentValue = 750.0f;
    d = evaluateRule(rule, ctx, toggle);
    TEST_ASSERT_EQUAL(ACTION_REQUEST_ON, d.action);

    // 950 — поза діапазоном → OFF
    inputs[0].currentValue = 950.0f;
    d = evaluateRule(rule, ctx, toggle);
    TEST_ASSERT_EQUAL(ACTION_REQUEST_OFF, d.action);
}

// Тест 4: Каскад SRC_RELAY_STATE == 1 AND SRC_TEMP_C > 24
void test_cascade_relay_and_temp(void) {
    RelayRule rule;
    memset(&rule, 0, sizeof(rule));
    rule.id = 0;
    rule.enabled = true;
    rule.targetRelayId = 1;
    rule.priority = 50;
    rule.src1Type = SRC_RELAY_STATE;
    rule.src1Index = 0;
    rule.op1 = OP_EQ;
    rule.val1 = 1.0f;
    rule.hasSecondCond = true;
    rule.combineAnd = true;
    rule.src2Type = SRC_TEMP_C;
    rule.src2Index = 0;
    rule.op2 = OP_GT;
    rule.val2 = 24.0f;
    rule.actionOnMatch = ACTION_REQUEST_ON;
    rule.actionOnElse = ELSE_OFF;

    RelayChannel relays[1];
    memset(relays, 0, sizeof(relays));
    relays[0].id = 0;
    relays[0].isOn = true;

    RuleEvalContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.dhtValid = true;
    ctx.tempC = 26.0f;
    ctx.relays = relays;
    ctx.relayCount = 1;

    bool toggle;
    // relay ON + temp 26 > 24 → ON
    ModuleDecision d = evaluateRule(rule, ctx, toggle);
    TEST_ASSERT_EQUAL(ACTION_REQUEST_ON, d.action);

    // relay ON + temp 22 < 24 → OFF
    ctx.tempC = 22.0f;
    d = evaluateRule(rule, ctx, toggle);
    TEST_ASSERT_EQUAL(ACTION_REQUEST_OFF, d.action);

    // relay OFF + temp 26 > 24 → OFF (перша умова false)
    relays[0].isOn = false;
    ctx.tempC = 26.0f;
    d = evaluateRule(rule, ctx, toggle);
    TEST_ASSERT_EQUAL(ACTION_REQUEST_OFF, d.action);
}

// Тест 5: Блокування правил при dhtValid == false
void test_dht_invalid_blocks(void) {
    RelayRule rule;
    memset(&rule, 0, sizeof(rule));
    rule.id = 0;
    rule.enabled = true;
    rule.targetRelayId = 0;
    rule.priority = 50;
    rule.src1Type = SRC_TEMP_C;
    rule.src1Index = 0;
    rule.op1 = OP_GT;
    rule.val1 = 20.0f;
    rule.actionOnMatch = ACTION_REQUEST_ON;
    rule.actionOnElse = ELSE_OFF;

    RuleEvalContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.dhtValid = false;
    ctx.tempC = 30.0f;  // Навіть якщо температура висока

    bool toggle;
    ModuleDecision d = evaluateRule(rule, ctx, toggle);
    // dhtValid=false → умова false → ELSE_OFF
    TEST_ASSERT_EQUAL(ACTION_REQUEST_OFF, d.action);

    // Те саме для вологості
    rule.src1Type = SRC_HUMIDITY;
    rule.val1 = 50.0f;
    ctx.humidity = 80.0f;
    d = evaluateRule(rule, ctx, toggle);
    TEST_ASSERT_EQUAL(ACTION_REQUEST_OFF, d.action);
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_humidity_hysteresis);
    RUN_TEST(test_latch_rising_edge_toggle);
    RUN_TEST(test_analog_between);
    RUN_TEST(test_cascade_relay_and_temp);
    RUN_TEST(test_dht_invalid_blocks);
    UNITY_END();
    return 0;
}
