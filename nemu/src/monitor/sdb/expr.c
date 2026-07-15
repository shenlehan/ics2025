/***************************************************************************************
* Copyright (c) 2014-2024 Zihao Yu, Nanjing University
*
* NEMU is licensed under Mulan PSL v2.
* You can use this software according to the terms and conditions of the Mulan PSL v2.
* You may obtain a copy of Mulan PSL v2 at:
*          http://license.coscl.org.cn/MulanPSL2
*
* THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
* EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
* MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
*
* See the Mulan PSL v2 for more details.
***************************************************************************************/

#include <isa.h>

/* We use the POSIX regex functions to process regular expressions.
 * Type 'man regex' for more information about POSIX regex functions.
 */
#include <regex.h>

enum {
  TK_NOTYPE = 256, TK_EQ,

  /* TODO: Add more token types */
  TK_NUMBER
};

static struct rule {
  const char *regex;
  int token_type;
} rules[] = {

  /* TODO: Add more rules.
   * Pay attention to the precedence level of different rules.
   */

  {" +", TK_NOTYPE},    // spaces
  {"\\+", '+'},         // plus
  {"==", TK_EQ},        // equal
  {"-", '-'},           // minus
  {"/", '/'},           // divide
  {"\\*", '*'},         // multiply
  {"\\(", '('},         // left parentheses
  {"\\)", ')'},         // right parentheses
  {"[0-9]+", TK_NUMBER} // numbers
};

#define NR_REGEX ARRLEN(rules)

static regex_t re[NR_REGEX] = {};

/* Rules are used for many times.
 * Therefore we compile them only once before any usage.
 */
void init_regex() {
  int i;
  char error_msg[128];
  int ret;

  for (i = 0; i < NR_REGEX; i ++) {
    ret = regcomp(&re[i], rules[i].regex, REG_EXTENDED);
    if (ret != 0) {
      regerror(ret, &re[i], error_msg, 128);
      panic("regex compilation failed: %s\n%s", error_msg, rules[i].regex);
    }
  }
}

typedef struct token {
  int type;
  char str[32];
} Token;

static Token tokens[32] __attribute__((used)) = {};
static int nr_token __attribute__((used))  = 0;

static bool make_token(char *e) {
  int position = 0;
  int i;
  regmatch_t pmatch;

  nr_token = 0;

  while (e[position] != '\0') {
    /* Try all rules one by one. */
    for (i = 0; i < NR_REGEX; i ++) {
      if (regexec(&re[i], e + position, 1, &pmatch, 0) == 0 && pmatch.rm_so == 0) {
        char *substr_start = e + position;
        int substr_len = pmatch.rm_eo;

        Log("match rules[%d] = \"%s\" at position %d with len %d: %.*s",
            i, rules[i].regex, position, substr_len, substr_len, substr_start);

        position += substr_len;

        /* TODO: Now a new token is recognized with rules[i]. Add codes
         * to record the token in the array `tokens'. For certain types
         * of tokens, some extra actions should be performed.
         */

        switch (rules[i].token_type) {
          case TK_NOTYPE: break;
          case '+': case '-':
          case '*': case '/':
          case '(': case ')':
          case TK_EQ:
            if (nr_token >= ARRLEN(tokens)) {
              Log("Too much token to parse!\n");
              assert(0);
            }
            tokens[nr_token].type = rules[i].token_type;
            ++nr_token;
            break;

          case TK_NUMBER:
            if (nr_token >= ARRLEN(tokens)) {
              Log("Too much token to parse!\n");
              assert(0);
            }
            if (substr_len < sizeof(tokens[nr_token].str)) {
              tokens[nr_token].type = TK_NUMBER;
              memcpy(tokens[nr_token].str, substr_start, substr_len);
              tokens[nr_token].str[substr_len] = 0;
            } else {
              Log("The number is too long to contain.\n");
              assert(0);
            }
            ++nr_token;
            break;
          default: TODO();
        }

        break;
      }
    }

    if (i == NR_REGEX) {
      printf("no match at position %d\n%s\n%*.s^\n", position, e, position, "");
      return false;
    }
  }

  return true;
}

static inline int get_token_priority(struct token t) {
  if (t.type == TK_NUMBER || t.type == '(' || t.type == ')') {
    return -1;
  }

  if (t.type == TK_EQ) {
    return 0;
  }

  if (t.type == '+' || t.type == '-') {
    return 1;
  }

  if (t.type == '*' || t.type == '/') {
    return 2;
  }

  return -2;
}

bool check_parentheses(int p, int q) {
  if (tokens[p].type != '(' || tokens[q].type != ')') {
    return false;
  }

  int depth = 0;
  for (int i = p; i <= q; i++) {
    if (tokens[i].type == '(') {
      depth++;
    } else if (tokens[i].type == ')') {
      depth--;

      if (depth < 0) {
        return false;
      }

      if (depth == 0 && i < q) {
        return false;
      }
    }
  }

  return depth == 0;
}

uint32_t eval(int p, int q) {
  if (p > q) {
    /* Bad expression */
    Log("BAD EXPRESSION: p=%d, q=%d\n", p, q);
    assert(0);
    return 0;
  } else if (p == q) {
    /* Single token.
     * For now this token should be a number.
     * Return the value of the number.
     */
    if (tokens[p].type != TK_NUMBER) {
      Log("BAD TOKEN at %d\n", p);
      assert(0);
      return 0;
    }
    return strtoul(tokens[p].str, NULL, 10);
  }
  else if (check_parentheses(p, q) == true) {
    /* The expression is surrounded by a matched pair of parentheses.
     * If that is the case, just throw away the parentheses.
     */
    return eval(p + 1, q - 1);
  }
  else {
    int op = -1;
    int depth = 0;
    for (int i = p; i <= q; ++i) {
      if (tokens[i].type == TK_NUMBER) {
        continue;
      }

      if (tokens[i].type == '(') {
        ++depth;
        continue;
      }

      if (tokens[i].type == ')') {
        --depth;
        if (depth < 0) {
          Log("Unmatched ')' at token %d\n", i);
          assert(0);
          return 0;
        }
        continue;
      }

      if (depth != 0) {
        continue;
      }

      int priority = get_token_priority(tokens[i]);
      if (priority < 0) {
        Log("Unknown operator at token %d\n", i);
        assert(0);
        return 0;
      }

      if (op == -1 || get_token_priority(tokens[op]) >= priority) {
        op = i;
      }
    }

    if (depth != 0 || op == -1) {
      Log("BAD EXPRESSION: p=%d, q=%d\n", p, q);
      assert(0);
      return 0;
    }

    uint32_t val1 = eval(p, op - 1);
    uint32_t val2 = eval(op + 1, q);

    switch (tokens[op].type) {
      case '+': return val1 + val2;
      case '-': return val1 - val2;
      case '*': return val1 * val2;
      case '/':
        if (val2 == 0) {
          Log("Division by zero\n");
          assert(0);
          return 0;
        }
        return val1 / val2;
      case TK_EQ: return val1 == val2;
      default:
        assert(0);
        return 0;
    }
  }
}

word_t expr(char *e, bool *success) {
  if (success == NULL) {
    return 0;
  }

  if (e == NULL) {
    *success = false;
    return 0;
  }

  if (!make_token(e)) {
    *success = false;
    return 0;
  }

  /* TODO: Insert codes to evaluate the expression. */
  if (nr_token == 0) {
    *success = false;
    return 0;
  }

  word_t result = eval(0, nr_token - 1);
  *success = true;
  return result;
}
