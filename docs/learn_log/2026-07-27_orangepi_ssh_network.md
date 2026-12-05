# 2026-07-27 - Orange Pi SSH 直连与共享网络排障

本文档主要记录电脑与 Orange Pi 有线直连后，如何逐步检查网关、转发和域名解析，恢复开发板通过电脑共享网络访问软件源。

## 1. 本次范围和最终结果

本次使用电脑的有线网口与 Orange Pi 5 直连，并由电脑把 Wi-Fi 网络共享给
Orange Pi。最终确认：

- 电脑与 Orange Pi 之间的本地链路正常。
- Orange Pi 能访问电脑侧网关 `10.42.0.1`。
- 修复电脑上的转发规则后，Orange Pi 能访问公网并解析域名。
- `sudo apt update` 已经能够正常访问 Ubuntu 和 Rockchip 软件源。

本次主要解决的是 SSH 直连所依赖的网络和共享上网问题。没有修改
`sshd_config`、SSH 端口、密码认证或密钥认证配置，因此不能把这些内容记录为
已经配置完成。

## 2. 实际网络拓扑

```text
Internet
   |
   | Wi-Fi: ELC608
   v
开发电脑
  wlo1: 192.168.123.85，网关 192.168.123.1
  enx00e04c1c5d20: 10.42.0.1，共享模式
   |
   | 有线直连
   v
Orange Pi 5
  enP4p65s0: 10.42.0.2/24
  默认网关: 10.42.0.1
```

在这个拓扑下，SSH 入口是：

```bash
ssh ubuntu@10.42.0.2
```

SSH 能连接只证明 `10.42.0.0/24` 内的本地链路可用，不代表 Orange Pi 已经能够
通过电脑访问互联网。

## 3. 最初现象

Orange Pi 执行：

```bash
sudo apt update
```

所有软件源都报告类似错误：

```text
Temporary failure resolving 'ports.ubuntu.com'
Temporary failure resolving 'ppa.launchpad.net'
```

普通用户执行 `ping` 时还出现：

```text
ping: socket: Operation not permitted
ping: => missing cap_net_raw+p capability or setuid?
```

这个错误表示当前 `ping` 程序缺少创建 raw socket 所需的权限或 capability，不能
据此判断网络是否连通。本次使用 `sudo ping` 继续诊断，没有在此阶段修改
`ping` 程序的权限。

## 4. 分层诊断过程

### 4.1 Orange Pi 的地址和路由正常

```bash
ip route
```

观察到：

```text
default via 10.42.0.1 dev enP4p65s0 proto static
10.42.0.0/24 dev enP4p65s0 proto kernel scope link src 10.42.0.2
```

继续测试电脑侧网关：

```bash
sudo ping -c 3 10.42.0.1
```

结果为 `0% packet loss`。这证明网线、两端地址、本地路由以及直连链路正常，也
解释了为什么本地 SSH 可以工作。

但是：

```bash
sudo ping -c 3 1.1.1.1
```

最初为 `100% packet loss`。问题因此不只是 DNS，而是 Orange Pi 的流量没有成功
经过电脑转发到公网。

### 4.2 电脑自身的上网和内核转发正常

电脑执行：

```bash
curl -I --connect-timeout 8 https://ports.ubuntu.com
sysctl net.ipv4.ip_forward
nmcli -f NAME,TYPE,DEVICE connection show --active
```

关键结果：

```text
HTTP/1.1 200 OK
net.ipv4.ip_forward = 1
有线连接 3  ethernet  enx00e04c1c5d20
ELC608      wifi      wlo1
```

这证明：

- 电脑自身能够通过 `wlo1` 访问互联网。
- Linux IPv4 forwarding 已启用。
- 用于 Orange Pi 的有线连接处于活动状态。

### 4.3 DNS stub 不是根因

Orange Pi 的 `/etc/resolv.conf` 包含：

```text
nameserver 127.0.0.53
```

这是 `systemd-resolved` 的本地 stub 地址，属于正常配置，不应直接手工编辑该
文件。此时 `getent hosts ports.ubuntu.com` 无法完成，是上游流量无法转发造成的
结果，而不是看到 `127.0.0.53` 就能断定配置错误。

### 4.4 NetworkManager 已经生成 NAT

电脑执行：

```bash
sudo ufw status verbose
sudo nft list ruleset | grep -E 'nm-shared|masquerade|enx00e04c1c5d20'
```

结果显示 UFW 不活动，并且 NetworkManager 已建立：

```text
table ip nm-shared-enx00e04c1c5d20
ip saddr 10.42.0.0/24 ip daddr != 10.42.0.0/24 masquerade
```

因此问题不是“没有选择与其他计算机共享”，也不是缺少 NAT masquerade 规则。

### 4.5 最终根因：Docker 阻止转发

电脑执行：

```bash
ip route get 1.1.1.1
sudo iptables -S FORWARD
sudo iptables -S DOCKER-USER
```

关键输出：

```text
1.1.1.1 via 192.168.123.1 dev wlo1 src 192.168.123.85
-P FORWARD DROP
-A FORWARD -j DOCKER-USER
-A FORWARD -j DOCKER-FORWARD
-N DOCKER-USER
```

NetworkManager 虽然已经创建共享网络的 NAT，但 Docker 把 `FORWARD` 链的默认
策略设为 `DROP`，而 `DOCKER-USER` 链中没有放行 Orange Pi 共享网段的规则。
转发数据包最终仍被丢弃。

## 5. 本次修复

在电脑上加入两条范围明确的规则：

```bash
sudo iptables -I DOCKER-USER 1 \
  -i enx00e04c1c5d20 -o wlo1 \
  -s 10.42.0.0/24 -j ACCEPT

sudo iptables -I DOCKER-USER 2 \
  -i wlo1 -o enx00e04c1c5d20 \
  -d 10.42.0.0/24 \
  -m conntrack --ctstate RELATED,ESTABLISHED -j ACCEPT
```

第一条只允许共享网段从 Orange Pi 有线接口发往电脑的 Wi-Fi 上行接口。第二条
只允许属于已建立连接的返回流量进入共享网段。没有把全局 `FORWARD` 策略改成
`ACCEPT`，也没有关闭防火墙。

## 6. 修复后的验证

Orange Pi 再次执行：

```bash
sudo ping -c 3 1.1.1.1
getent hosts ports.ubuntu.com
sudo apt update
```

观察到：

- `1.1.1.1`：3 个包全部返回，`0% packet loss`。
- `getent`：成功返回 `ports.ubuntu.com` 的地址记录。
- `apt update`：Ubuntu、Rockchip 和 Panfork 软件源均开始正常获取索引。

这三个检查分别验证了公网 IP 连通、DNS 解析和实际软件源访问，不能只用其中一个
结果代替全部验证。

## 7. 重启和持久化注意事项

本次加入的 `iptables` 规则是运行时规则。电脑重启、Docker 重启或防火墙规则重载
后可能消失。出现相同问题时先检查：

```bash
sudo iptables -S DOCKER-USER
```

如果上面的两条 `ACCEPT` 规则不存在，需要重新添加。永久保存规则尚未在本次操作
中完成，后续应选择能够与 NetworkManager 和 Docker 启动顺序配合的持久化方式，
并在重启后重新验证。不要为了省事执行全局的：

```bash
sudo iptables -P FORWARD ACCEPT
```

该命令会扩大所有转发流量的放行范围，不符合本次只允许
`10.42.0.0/24`、`enx00e04c1c5d20` 和 `wlo1` 的安全边界。

## 8. 可复用结论

- 能 SSH 到设备，只能证明本地链路可达，不能证明设备能够访问互联网。
- `Temporary failure resolving` 表面是 DNS 错误，但仍要先测试公网 IP，排除底层
  转发失败。
- `127.0.0.53` 通常是 `systemd-resolved` 的正常本地 stub，不应直接覆盖
  `/etc/resolv.conf`。
- NetworkManager 显示“与其他计算机共享”且存在 masquerade 规则，仍可能被
  Docker 的 `FORWARD DROP` 阻止。
- 修复转发问题时应按网段、入口、出口和连接状态精确放行，避免全局开放。
- 网络修复必须至少验证本地网关、公网 IP、DNS 和实际目标服务四层结果。
