# ESP-Claw GitFlow 分支管理流程

## 分支策略

```
上游仓库 (espressif/esp-claw)              你的 Fork (liuyuyan6100)
════════════════════════════              ═══════════════════════════

upstream/master                            github/master + gitee/master
     │                                          │
     │  git fetch upstream                      │  只做同步，不直接提交
     │  git merge upstream/master               │
     │◄─────────────────────────────────────────┘
     │
     │
┌────┴────────────────────────────────────────────────────────────┐
│                         master 分支                               │
│                   永远 === upstream/master                        │
│                      只同步，不开发                                │
└─────────────────────────────────────────────────────────────────┘
     │
     │  git rebase master（上游更新后）
     ▼
┌─────────────────────────────────────────────────────────────────┐
│                        develop 分支                               │
│                    你的所有改动都在这里                             │
│                                                                  │
│   ac2a2ec ← 1df02f4 ← 718ae46 ← 你的新 commit...                 │
│   (上游)    (搭建环境)  (编译烧录)                                 │
└─────────────────────────────────────────────────────────────────┘
     │
     │  git checkout -b feat/xxx（需要提 PR 时）
     ▼
┌─────────────────────────────────────────────────────────────────┐
│                     feat/xxx 功能分支                              │
│                    干净的单个功能改动                               │
│                    完成后 → 提 PR 到 upstream                      │
└─────────────────────────────────────────────────────────────────┘
```

---

## 日常操作流程

### 日常开发

```
┌──────────┐    git add/commit     ┌──────────┐    git push    ┌──────────┐
│  develop  │ ──────────────────→  │  develop  │ ────────────→ │  github   │
│  (本地)   │                      │  (本地)   │               │  + gitee  │
└──────────┘                      └──────────┘               └──────────┘
```

### 上游更新时同步

```
┌──────────┐  fetch   ┌──────────┐  merge    ┌──────────┐
│ upstream  │ ──────→ │  master   │ ────────→ │  master   │  push ──→ github/gitee
│  /master  │         │  (本地)   │           │  (本地)   │
└──────────┘         └──────────┘           └──────────┘
                                                   │
                                              rebase │
                                                   ▼
                                            ┌──────────┐
                                            │  develop  │  force push ──→ github/gitee
                                            │  (本地)   │
                                            └──────────┘
```

### 提 PR 给上游

```
┌──────────┐   checkout -b    ┌──────────┐   开发完成   ┌──────────┐
│  develop  │ ──────────────→ │ feat/xxx  │ ──────────→ │  github   │
│          │                  │  (本地)   │    push     │  (远程)   │
└──────────┘                  └──────────┘             └──────────┘
                                                               │
                                                   网页提 PR   │
                                                               ▼
                                                         espressif/esp-claw
                                                              master
```

---

## 完整命令速查

### 日常开发

```powershell
git checkout develop
git add .
git commit -m "..."
git push
```

### 上游更新

```powershell
git fetch upstream
git checkout master; git merge upstream/master
git push
git checkout develop; git rebase master
git push --force
```

### 提 PR 给上游

> **什么时候需要提 PR？** 当你写了一个值得反馈给上游的功能或修复时（bug 修复、新功能、文档改进等）。如果只是自己的定制改动，不需要提 PR，在 develop 上开发即可。

**第一步：终端操作**

```powershell
git checkout develop
git checkout -b feat/xxx
# ... 写代码，commit ...
git push
```

**第二步：网页操作**

1. 打开你的 GitHub Fork 页面 `https://github.com/liuyuyan6100/esp32claw`
2. 页面顶部会提示 `feat/xxx had recent pushes`，点击 **Compare & pull request** 按钮
3. 确认 PR 方向：

```
base repository: espressif/esp-claw     base: master    ← 合入目标
head repository: liuyuyan6100/esp32claw  compare: feat/xxx ← 你的改动
```

4. 填写标题和描述，点击 **Create pull request** 提交

**第三步：PR 合入后清理**

```powershell
git checkout develop
git branch -d feat/xxx            # 删除本地功能分支
git push --delete feat/xxx        # 删除远程功能分支
```

---

## 分支清理

### PR 合入后清理 feat 分支

```
┌──────────┐    PR 合入     ┌──────────┐    删除本地    ┌──────────┐
│ feat/xxx  │ ────────────→ │  develop  │ ←─────────── │ feat/xxx  │
│  (远程)   │               │  (本地)   │  branch -d   │  (本地)   │
└──────────┘               └──────────┘               └──────────┘
                                  │
                            push --delete │
                                  ▼
                           ┌──────────┐
                           │ feat/xxx  │  ✕ 已删除
                           │  (远程)   │
                           └──────────┘
```

```powershell
# 1. 切回 develop
git checkout develop

# 2. 删除本地功能分支
git branch -d feat/xxx

# 3. 删除远程功能分支
git push --delete feat/xxx
```

### 废弃的 feat 分支（PR 被拒或不再需要）

```powershell
git checkout develop
git branch -D feat/xxx             # -D 强制删除（未合入的分支用 -d 会拒绝）
git push --delete feat/xxx
```

### 查看和清理本地分支

```powershell
git branch                         # 查看本地分支
git branch -a                      # 查看所有分支（含远程）
git branch -d 分支名                # 删除已合入的分支
git branch -D 分支名                # 强制删除（未合入）
```

### 清理远程已删除的分支引用

```powershell
git remote prune github            # 清理 github 远程已删除的分支引用
git fetch --prune                  # 拉取时自动清理
```

---

## 完整生命周期

```
                     日常开发循环
                    ┌──────────────┐
                    │              │
                    ▼              │
  ┌──────────┐  commit  ┌──────────┐  push  ┌──────────┐
  │  develop  │ ──────→ │  develop  │ ─────→ │  github   │
  │  (本地)   │ ←────── │  (本地)   │        │  + gitee  │
  └──────────┘  继续开发 └──────────┘        └──────────┘
       │                                          │
       │  checkout -b                    网页 Compare & PR
       ▼                                          │
  ┌──────────┐  commit  ┌──────────┐  push        │
  │ feat/xxx  │ ──────→ │ feat/xxx  │ ────────────┘
  │  (本地)   │         │  (本地)   │
  └──────────┘         └──────────┘
       │                    │
       │   PR 合入后         │  PR 被拒
       ▼                    ▼
  branch -d             branch -D
  push --delete         push --delete
       │                    │
       ▼                    ▼
  ┌──────────┐         ┌──────────┐
  │ feat/xxx  │         │ feat/xxx  │
  │   ✕ 删除  │         │   ✕ 删除  │
  └──────────┘         └──────────┘
```

---

## 远程仓库配置

| 远程名称 | 地址 | 用途 |
|---|---|---|
| `upstream` | `https://github.com/espressif/esp-claw.git` | 官方上游仓库，只拉取 |
| `github` | `https://github.com/liuyuyan6100/esp32claw.git` | 你的 GitHub Fork |
| `gitee` | `https://gitee.com/liuyuyan6100/esp32claw.git` | 你的 Gitee Fork |