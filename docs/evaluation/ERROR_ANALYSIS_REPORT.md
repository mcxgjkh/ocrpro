# 识别错误分析（stage5_en_preds_test.jsonl）

- 样本 2915，参考字符 102599；替换 39184 / 漏识别 17619 / 多识别 1165。
- 未登录字符命中样本：0。

## 字符类别错误率

| 类别 | 参考字符数 | 错误数 | 错误率 |
| --- | ---: | ---: | ---: |
| latin | 97997 | 34937 | 0.3565 |
| digit | 243 | 223 | 0.9177 |
| ascii_punct | 4359 | 2051 | 0.4705 |

## 高频混淆对（Top 30）

| 参考字符 | 被识别为 | 次数 |
| --- | --- | ---: |
| o | a | 539 |
| m | n | 436 |
| a | o | 423 |
| a | e | 278 |
| e | a | 277 |
| s | e | 250 |
| u | n | 237 |
| s | r | 219 |
| o | e | 213 |
| t | l | 205 |
| . | e | 204 |
| r | n | 202 |
| n | r | 188 |
| t | d | 174 |
| t | e | 170 |
| e | o | 167 |
| u | a | 166 |
| n | m | 159 |
| h | t | 159 |
| n | e | 158 |
| d | e | 147 |
| l | e | 146 |
| s | n | 145 |
| w | u | 141 |
| n | u | 128 |
| v | r | 127 |
| o | s | 123 |
| h | l | 120 |
| , | e | 120 |
| r | e | 117 |

## 错误最多的字符（Top 30）

| 字符 | 出现次数 | 错误次数 | 错误率 |
| --- | ---: | ---: | ---: |
| e | 12029 | 5487 | 0.4561 |
| a | 7826 | 4317 | 0.5516 |
| n | 6573 | 4205 | 0.6397 |
| o | 7389 | 4107 | 0.5558 |
| t | 8617 | 3902 | 0.4528 |
| r | 5678 | 3868 | 0.6812 |
| s | 5988 | 3627 | 0.6057 |
| l | 3972 | 2688 | 0.6767 |
| h | 5804 | 2587 | 0.4457 |
| u | 2816 | 2448 | 0.8693 |
| i | 6321 | 1941 | 0.3071 |
| d | 4090 | 1779 | 0.435 |
| m | 2183 | 1663 | 0.7618 |
| w | 2262 | 1566 | 0.6923 |
| c | 2327 | 1506 | 0.6472 |
| b | 1466 | 1088 | 0.7422 |
| f | 2124 | 1086 | 0.5113 |
| g | 2026 | 885 | 0.4368 |
| v | 961 | 871 | 0.9063 |
| . | 1326 | 834 | 0.629 |
| y | 1848 | 801 | 0.4334 |
| p | 1632 | 748 | 0.4583 |
| k | 726 | 720 | 0.9917 |
| , | 1331 | 616 | 0.4628 |
| ' | 429 | 365 | 0.8508 |
| " | 576 | 325 | 0.5642 |
| - | 362 | 260 | 0.7182 |
| I | 306 | 232 | 0.7582 |
| S | 241 | 225 | 0.9336 |
| H | 196 | 202 | 1.0306 |

## 按行长度分桶

| 行长 | 样本 | 参考字符 | 编辑次数 | CER |
| --- | ---: | ---: | ---: | ---: |
| 1-10 | 47 | 367 | 166 | 0.4523 |
| 11-25 | 243 | 4998 | 2029 | 0.406 |
| 26-50 | 2533 | 92037 | 33601 | 0.3651 |
| 51+ | 92 | 5197 | 2580 | 0.4964 |

## 错误最多的书写者（Top 30）

| 书写者 | 样本 | 参考字符 | 编辑次数 | CER |
| --- | ---: | ---: | ---: | ---: |
| iam_split_test | 2915 | 102599 | 38376 | 0.374 |

## 按数据集

| 数据集 | 样本 | 参考字符 | 编辑次数 | CER |
| --- | ---: | ---: | ---: | ---: |
| iam-line-teklia | 2915 | 102599 | 38376 | 0.374 |

## 最难样本（Top 50）

- sample 2658 (writer iam_split_test, edits 53/53): ref='----------------------------------------' pred='trIrlhtalbd.'
- sample 1757 (writer iam_split_test, edits 49/63): ref='ofhumour,thatIsaiah.Hebangeddowntherecei' pred='atraniithaid.Atangptantssanin,mymind,e'
- sample 1744 (writer iam_split_test, edits 46/58): ref='Shewasalreadyupthebussteps,andthebuswasa' pred='ssosdandywypthtrtar.wibthenonmnayhiagaht'
- sample 1760 (writer iam_split_test, edits 46/62): ref='"Andwhatareyougoingtodoaboutit?"Tendenti' pred='"WahidtapgoiyhathbattA\'bunstint.Bhctrne'
- sample 1755 (writer iam_split_test, edits 45/60): ref='"Lefthereallright,"saidIfor."Two-thirty-' pred='taldafaidebhathubyhie,oabad.yfe'
- sample 65 (writer iam_split_test, edits 44/63): ref='FourthGospelbyexplanationsbasedonassumed' pred='taillGogprtIytontocbenlonooelshandhiolio'
- sample 1740 (writer iam_split_test, edits 43/64): ref='"Good-bye,Morfydd."Hesoughttoenfoldherin' pred='"iyar,hagh\'teroagttunlaterifiams,atounto'
- sample 1756 (writer iam_split_test, edits 43/59): ref='themask,now,Ifordid."DaiPugh,"hebellowed' pred='sArmait,aiortihaiRngfifelladariangente'
- sample 62 (writer iam_split_test, edits 42/66): ref='planandtothedifferentpublicforwhich,orag' pred='oheandIthdeantponlkebrsahintrarspeistahi'
- sample 1747 (writer iam_split_test, edits 42/62): ref='onthosefifteenmilesofmountainroads,itdis' pred='artrarlternadhrinteinsatittingpendtronth'
- sample 1750 (writer iam_split_test, edits 42/59): ref='SothebussetoutforLlangrwl.Butitneverreac' pred='suhrhndatfoilungpat.ttitsaoswaletbearasn'
- sample 2746 (writer iam_split_test, edits 42/57): ref='"Blessyou!IhopeLukeissuitablygrateful,da' pred='Carar"taeukeswimouoe,mains."a,me'
- sample 1742 (writer iam_split_test, edits 41/63): ref='waving,unkissed,fromthewindow.AndDai,ont' pred='raigiindlontoindr,tisi,othepinettraigie'
- sample 1754 (writer iam_split_test, edits 41/57): ref='supposedtoleaveattwo-twenty.""Whosaysso?' pred='mototeanttartady"undspa\'jgontindll.e'
- sample 2727 (writer iam_split_test, edits 41/53): ref="which'lark'shewouldhavetostop,onlythatsi" pred='wneeetaedarissm,antispitoae'
- sample 1759 (writer iam_split_test, edits 40/57): ref='"Whatdoyouwantmetodo?Sendoutasheriff\'spo' pred='"sattroypintisteta,andataSulgfroit!thtin'
- sample 66 (writer iam_split_test, edits 39/65): ref='Thereisawholegroupoftheorieswhichattempt' pred='dorei-abkegopottharserahidtorpttoopheist'
- sample 70 (writer iam_split_test, edits 39/60): ref='originalwaswrittenonaroll,orcodex,whichf' pred='opintosecrtheronaal,ocbe,iteiheonlrae'
- sample 1741 (writer iam_split_test, edits 39/58): ref='heartthatMorfyddwasleavinghimassurelyass' pred='hatthatiagntarigtiadyntormsteungaiine'
- sample 1752 (writer iam_split_test, edits 39/56): ref='reasonably."Startrunningpunctualandwhere' pred='walythatmaingpuateudadtsrage"Bane'
