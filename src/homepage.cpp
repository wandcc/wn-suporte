// The first page: connect with a code, share with a code, and the computers
// that already let this one in.
#include "home.h"
#include "language.h"
#include "brandinfo.h"
#include "circle.h"
#include "code.h"
#include "computers.h"
#include "deviceid.h"
#include "log.h"
#include "marks.h"
#include "parts.h"
#include "secretstore.h"
#include "sshhosts.h"
#include "team.h"
#include "viewingsession.h"
#include "workspace.h"
#include <QApplication>
#include <QClipboard>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QSettings>
#include <QTimer>

namespace flux {
using namespace parts;
namespace {
const QString product=QString::fromUtf8(brand::name);
QString connectNote() {return tr("Type the code it shows, or its address or name.");}
}
QWidget *Home::connectPage() {
    auto *page=new QWidget;auto *v=column(page,0,18);rooms.append(v);
    banner=new QWidget;
    if (brand::clientOnly) {
        // One centered screen: badge, name, status, then the code card.
        auto *head=column(banner,0,6);
        auto *badge=label("WN","wnBadge");badge->setAlignment(Qt::AlignCenter);ui::fix(badge,54,54);
        auto *badgeRow=row(head);badgeRow->addStretch();badgeRow->addWidget(badge);badgeRow->addStretch();
        auto *name=label(product,"wnTitle");name->setAlignment(Qt::AlignCenter);head->addWidget(name);
        auto *org=label(QString::fromUtf8(brand::organization),"wnSubtitle");org->setAlignment(Qt::AlignCenter);head->addWidget(org);
        wnStatus=label(tr("● Ready to connect"),"wnStatus");
        auto *statusRow=row(head);statusRow->addStretch();statusRow->addWidget(wnStatus);statusRow->addStretch();
    } else {
        auto *wnHead=horizontal(banner,12);
        auto *greeting=column(nullptr,0,2);wnHead->addLayout(greeting,1);
        greeting->addWidget(label(product,"wnTitle"));
        greeting->addWidget(label(QString::fromUtf8(brand::organization),"wnSubtitle"));
        wnStatus=label(tr("● Ready to connect"),"wnStatus");wnHead->addWidget(wnStatus,0,Qt::AlignVCenter);
    }
    v->addWidget(banner);

    sessionCard=frame("card");
    auto *now=horizontal(sessionCard,12);now->setContentsMargins(18,12,12,12);
    now->addWidget(tile(Icon::MonitorPair,36,20));now->addWidget(label(tr("You are connected"),"rowTitle"),1);
    sessionList=button(tr("Open windows"),"soft");sessionList->setObjectName("activeSessions");
    auto *list=new QMenu(sessionList);sessionList->setMenu(list);
    connect(list,&QMenu::aboutToShow,this,[this,list]{list->clear();populateSessions(list,nullptr);});
    now->addWidget(sessionList);sessionCard->hide();v->addWidget(sessionCard);

    computersArea=new QWidget;auto *mine=column(computersArea,0,10);
    auto *head=row(mine);head->addWidget(label(tr("Quick access"),"heading"),1);
    auto *all=button("","link");
    connect(all,&QPushButton::clicked,this,[this]{openLibrary(Library::Computers);});
    head->addWidget(all);
    computers=new ComputerGrid(1);mine->addWidget(computers);
    connect(computers,&ComputerGrid::arranged,all,[this,all]{
        all->setText(computers->hiddenCount()?tr("See all %1").arg(computers->count()):tr("Manage"));
        all->setAccessibleName(computers->hiddenCount()?tr("See all your computers"):tr("Manage your computers"));
    });
    computersArea->hide();v->addWidget(computersArea);

    tailnetArea=new QWidget;auto *net=column(tailnetArea,0,10);
    net->addWidget(label(tr("Your computers on Tailscale"),"heading"));
    tailnet=new ComputerGrid(1);tailnet->setAccessibleName(tr("Your computers on Tailscale"));net->addWidget(tailnet);
    tailnetArea->hide();v->addWidget(tailnetArea);
    aroundArea=new QWidget;auto *here=column(aroundArea,0,10);
    here->addWidget(label(tr("On this network"),"heading"));
    around=new ComputerGrid(1);around->setAccessibleName(tr("Computers on this network"));here->addWidget(around);
    aroundArea->hide();v->addWidget(aroundArea);

    auto *both=horizontal(nullptr,16);v->addLayout(both);homeColumns=both;
    // Use another computer.
    connectCard=frame("card");both->addWidget(connectCard,1);
    if (brand::clientOnly) connectCard->hide(); // The client never connects out.
    auto *c=column(connectCard,20,0);cardLayouts.append(c);
    auto *title=row(c,12);
    auto *words=column(nullptr,0,2);title->addLayout(words,1);
    words->addWidget(new Elided(tr("Access another computer"),"heading"));
    connectHint=label(connectNote(),"note");connectHint->hide();words->addWidget(connectHint);
    c->addSpacing(16);
    inviteLabel=label(tr("Code from the other computer"),"field");inviteLabel->hide();c->addWidget(inviteLabel);
    inputBox=frame("input");inputBox->setProperty("large",true);ui::fix(inputBox,0,50);
    auto *input=horizontal(inputBox,9);input->setContentsMargins(14,0,7,0);
    field=new QLineEdit;field->setObjectName("embedded");field->setAccessibleName(tr("Code from the other computer"));
    field->setAccessibleDescription(tr("Twelve digits. An invitation link works too."));
    inviteLabel->setBuddy(field);
    field->setMaxLength(256);field->setPlaceholderText(tr("Type the 12-digit code"));field->setMinimumWidth(40);
    field->setFont(ui::figures(field->font()));
    field->setInputMethodHints(Qt::ImhPreferNumbers|Qt::ImhNoPredictiveText);field->installEventFilter(this);
    input->addWidget(field,1);
    paste=action(tr("Paste"),Icon::Clipboard,"paste");paste->setToolTip(tr("Paste a code or an invitation link"));
    input->addWidget(paste);
    auto *connectRow=horizontal(nullptr,10);connectRow->addWidget(inputBox,1);
    go=primary(tr("Connect"));ui::fix(go,0,50);connectRow->addWidget(go);
    c->addLayout(connectRow);
    error=label("","error");error->hide();c->addWidget(error);
    connect(field,&QLineEdit::textEdited,this,&Home::shapeCode);
    connect(field,&QLineEdit::textChanged,this,[this](const QString &s){
        setError({});showNotice({});
        if (!team->signedIn() && !team->managed()) {
            const auto digits=Code::digits(s);
            const auto parsed=DeviceId::verify(s.trimmed());
            if (Code::valid(digits)) connectHint->setText(tr("That is a complete code. Choose Connect."));
            else if (const auto trouble=Code::trouble(digits);!trouble.isEmpty()) setError(trouble);
            else if (const auto ssh=SshHosts::typed(s)) connectHint->setText(tr("Opens SSH to %1: a terminal, files and tunnels.").arg(ssh->address()));
            else if (const auto place=Places::typed(s);place && parsed.link.isEmpty() && digits.isEmpty())
                connectHint->setText(tr("Connects to the computer at %1.").arg(place->text()));
            else connectHint->setText(!parsed.fingerprint.isEmpty()?tr("Signed host ID · %1").arg(parsed.fingerprint):
                !parsed.link.isEmpty()?tr("An invitation link. Choose Connect."):connectNote());
        }
        const bool empty=s.isEmpty();paste->setAccessibleName(empty?tr("Paste"):tr("Clear"));fitPaste();
        paste->setIcon(ui::glyph(empty?Icon::Clipboard:Icon::Close,Tone::OnTint));
        paste->setToolTip(empty?tr("Paste a code or an invitation link"):tr("Clear the code"));
    });
    connect(paste,&QPushButton::clicked,this,[this]{
        if (!field->text().isEmpty()) {field->clear();field->setFocus();return;}
        const auto text=qApp->clipboard()->text().trimmed();
        const auto digits=Code::digits(text);
        if (digits.isEmpty() && DeviceId::verify(text).link.isEmpty() && !SshHosts::typed(text) && !Places::typed(text)) {
            setError(text.isEmpty()?tr("Nothing is copied yet. Type the code instead."):tr("What you copied is not a code, an invitation link or an address."));
            field->setFocus();return;
        }
        field->setText(digits.isEmpty()?text:Code::grouped(digits));
        if (digits.isEmpty()) field->setCursorPosition(0);
        field->setFocus();
    });
    connect(field,&QLineEdit::returnPressed,this,&Home::join);
    connect(go,&QPushButton::clicked,this,&Home::join);
    // Let someone use this one.
    shareCard=frame("card");both->addWidget(shareCard,1);
    auto *s=column(shareCard,20,0);cardLayouts.append(s);
    title=row(s,12);
    words=column(nullptr,0,2);title->addLayout(words,1);
    auto *codeTitle=new Elided(tr("YOUR ACCESS CODE"),"wnCodeLabel");codeTitle->setAlignment(Qt::AlignCenter);
    words->addWidget(codeTitle);
    shareNote=label("","note");shareNote->hide();words->addWidget(shareNote);
    s->addSpacing(16);
    auto *asked=row(s,4);auto *who=label(tr("The other person can"),"field");who->hide();asked->addWidget(who,1);
    auto *more=button(tr("Options"),"link");more->setProperty("inline",true);
    more->setAccessibleName(tr("More sharing options"));more->setToolTip(tr("Choose screens, sound, files and more"));
    more->hide();asked->addWidget(more); // Sharing options live on the Share page (side icon).
    connect(more,&QPushButton::clicked,this,[this]{showPage(1);});
    quickLevel=new Segments(tr("The other person can"),{tr("Use this computer"),tr("Only watch")},
        {tr("They see the screen, use the mouse and keyboard, hear sound and copy files."),tr("They see the screen and cannot change anything.")});
    ui::fix(quickLevel,0,50);quickLevel->hide();s->addWidget(quickLevel); // Use/watch choice lives on the Share page.
    for (auto *b:quickLevel->group->buttons()) b->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
    connect(quickLevel->group,&QButtonGroup::idClicked,this,[this](int id){chooseLevel(id==0);});
    s->addSpacing(6);auto *pass=label(brand::clientOnly?tr("Give this code to the technician. You approve access before it starts.")
        :tr("Give this code to the technician to access your computer."),"note");pass->setAlignment(Qt::AlignCenter);s->addWidget(pass);
    openShare=primary(tr("Show my code"));s->addWidget(openShare);
    openShare->setAccessibleDescription(tr("Shows a code to type on the other computer"));
    connect(openShare,&QPushButton::clicked,this,&Home::quickShare);

    howTo=frame("card");auto *how=column(howTo,20,14);
    how->addWidget(label(tr("How to connect two computers"),"heading"));
    auto *steps=horizontal(nullptr,18);how->addLayout(steps);
    const QStringList texts{tr("Open %1 on both computers.").arg(product),
        tr("On the computer you want to use, choose Show code."),
        tr("Type that code here, choose Connect, then Allow over there.")};
    for (int i=0;i<texts.size();++i) {
        auto *r=horizontal(nullptr,11);steps->addLayout(r,1);
        auto *number=label("","step");fillStep(number,i+1,false);r->addWidget(number,0,Qt::AlignTop);
        auto *text=label(texts[i],"body");text->setContentsMargins(0,4,0,0);r->addWidget(text,1,Qt::AlignTop);
    }
    both->removeWidget(shareCard);both->insertWidget(0,shareCard,1);
    v->addWidget(howTo);
    auto *foot=label(tr("Secure, encrypted connection")+" · "+QString::fromUtf8(brand::organization),"wnFooter");
    foot->setAlignment(Qt::AlignCenter);v->addWidget(foot);
    if (brand::clientOnly) {
        // The legal notices stay reachable, without opening any settings.
        auto *about=button(tr("About"),"link");about->setProperty("inline",true);
        auto *unattended=button(tr("Unattended access"),"link");unattended->setProperty("inline",true);
        auto *aboutRow=row(v);aboutRow->addStretch();aboutRow->addWidget(unattended);aboutRow->addWidget(about);aboutRow->addStretch();
        connect(about,&QPushButton::clicked,this,[this]{showHelp();});
        connect(unattended,&QPushButton::clicked,this,&Home::openClientUnattended);
    }
    v->addStretch(1);
    connect(computers,&ComputerGrid::chosen,this,&Home::openComputer);
    connect(computers,&ComputerGrid::menuWanted,this,&Home::computerMenu);
    connect(around,&ComputerGrid::chosen,this,&Home::openComputer);
    connect(around,&ComputerGrid::menuWanted,this,[this](const Saved::Device &device,QMenu *menu){
        menu->addAction(ui::glyph(Icon::Connect),tr("Connect"),this,[this,device]{openComputer(device);});
        menu->addAction(ui::glyph(Icon::Copy),tr("Copy address"),this,[device]{qApp->clipboard()->setText(device.place);});
        menu->addSeparator();
        menu->addAction(ui::glyph(Icon::Hide),tr("Don’t show computers on this network"),this,[this]{
            showNetwork(false);
            showNotice(tr("You can show them again under Settings, Connection."),true);
        });
    });
    connect(tailnet,&ComputerGrid::chosen,this,&Home::openComputer);
    connect(tailnet,&ComputerGrid::menuWanted,this,[this](const Saved::Device &device,QMenu *menu){
        menu->addAction(ui::glyph(Icon::Connect),tr("Connect"),this,[this,device]{openComputer(device);});
        menu->addAction(ui::glyph(Icon::Copy),tr("Copy address"),this,[device]{qApp->clipboard()->setText(device.place);});
        menu->addSeparator();
        menu->addAction(ui::glyph(Icon::Hide),tr("Don’t show computers on Tailscale"),this,[this]{
            QSettings().setValue("tailscaleComputers",false);lookOnTailscale();
            showNotice(tr("You can show them again under Settings, Connection."),true);
        });
    });
    return scrolling(page);
}
void Home::fillStep(QLabel *step,int number,bool done) {
    step->setAlignment(Qt::AlignCenter);ui::fix(step,28,28);
    step->setAccessibleName(tr("Step %1%2").arg(number).arg(done?tr(", done"):""));
    setFlag(step,"done",done);
    if (done) mark(step,Icon::Check);
    else step->setText(QString::number(number));
}
// Only its icon where the code needs the room.
void Home::fitPaste() {
    const auto name=field->text().isEmpty()?tr("Paste"):tr("Clear");
    const bool room=connectCard->width()>=ui::dp(330);
    paste->setText(room?name:QString());
    if (inputBox->property("snug").toBool()!=!room) {setFlag(inputBox,"snug",!room);repolish(field);}
}
// Groups of four while someone types, like the other screen shows them.
void Home::shapeCode() {
    const auto text=field->text();
    const auto digits=Code::digits(text);
    if (digits.isEmpty() || digits.size()>Code::length) return;
    const auto shaped=Code::grouped(digits);
    if (shaped==text) return;
    const int before=int(Code::digits(text.left(field->cursorPosition())).size());
    field->setText(shaped);
    field->setCursorPosition(before+(before?(before-1)/4:0));
}
void Home::updateHome() {
    const bool personal=!team->signedIn() && !team->managed();
    const bool permit=team->role()!="guest" && team->role()!="viewer";
    const bool visiting=!sessions.isEmpty();
    // Simple main screen, with quick access to the computers already
    // accessed: one click reconnects, the card menu renames. The full
    // lists live behind the Computers side icon, the how-to behind Help.
    computersArea->setVisible(!brand::clientOnly && personal && computers->count()>0);
    tailnetArea->setVisible(false);
    aroundArea->setVisible(false);
    howTo->setVisible(false);
    sessionCard->setVisible(visiting);
    sessionList->setText(sessions.size()==1?tr("Show window"):tr("Open windows (%1)").arg(sessions.size()));
    shareCard->setVisible(permit && !visiting);
    if (wnStatus) wnStatus->setVisible(permit && !visiting);
    openShare->setEnabled(permit && !visiting);
    quickLevel->setEnabled(personal && permit);
    // Wayland and some teams can only share for watching.
    quickLevel->group->button(0)->setEnabled(control->isEnabled());
    quickLevel->setCurrent(control->isEnabled() && preferControl()?0:1);
    const int allowed=personal?int(Saved::devices(true).size()):0;
    shareNote->setText(!personal?tr("Choose who may see it."):allowed?tr("%1 can also connect anytime.")
        .arg(allowed==1?tr("1 computer"):tr("%1 computers").arg(allowed)):tr("Shows a code that lets someone in."));
}
void Home::quickShare() {
    if (busy() || !sessions.isEmpty()) return;
    if (team->signedIn() || team->managed()) return showPage(1);
    refresh();
    setLevel(quickLevel->current()==0);
    // The Share page says what is missing, such as a screen.
    if (!share->isEnabled()) return showPage(1);
    host();
}
void Home::askForCode(const QString &computer) {
    showPage(0);
    field->setFocus(Qt::ShortcutFocusReason);
    connectHint->setText(tr("Choose Show code on %1, then type it here.").arg(computer));
    ui::announce(field,connectHint->text());
}
void Home::openComputer(const Saved::Device &device) {
    for (auto *s:sessions) if (s->computer==device.key && !device.key.isEmpty() && !s->ending()) return s->focus();
    if (device.key.isEmpty() || presenceOf(device)==Presence::Removed) {
        // With an address, that computer says itself what it takes to come in.
        if (const auto place=Places::typed(device.place)) {
            wake(device); // In case it sleeps. It asks who comes once it is awake.
            return joinAddress(*place,Saved::nameOf(device));
        }
        return askForCode(Saved::nameOf(device));
    }
    if (!device.local && askAboutRelays([this,device]{openComputer(device);})) return;
    // Read again, as its addresses may have changed since the card was made.
    for (const auto &d:Saved::devices(false)) if (d.key==device.key)
        return !d.cards.isEmpty() && presenceOf(d)==Presence::Offline?wakeAndOpen(d):reconnect(d);
    refreshDevices();
}
void Home::computerMenu(const Saved::Device &device,QMenu *menu) {
    const auto name=Saved::nameOf(device);
    if (!device.key.isEmpty()) {
        menu->addAction(ui::glyph(Icon::Connect),tr("Connect"),this,[this,device]{openComputer(device);});
        menu->addAction(ui::glyph(Icon::Pencil),tr("Rename…"),this,[this,device,name]{
            bool ok=false;
            const auto next=QInputDialog::getText(this,tr("Rename computer"),tr("Name on this computer"),QLineEdit::Normal,name,&ok);
            if (!ok) return;
            Saved::setNickname(device.key,next.trimmed()==device.name?QString():next);
            refreshDevices();
        });
        addShells(menu,device.key);
        if (!device.cards.isEmpty() && presenceOf(device)==Presence::Offline) menu->addAction(ui::glyph(Icon::Sun),tr("Wake it up"),this,[this,device,name]{
            wake(device);
            showNotice(tr("Called %1 awake. It can take a minute until it answers.").arg(name),true);
        })->setObjectName("wakeComputer");
        menu->addSeparator();
        if (device.via.isEmpty()) menu->addAction(ui::glyph(Icon::ArrowUpRight),tr("Put on the desktop"),this,[this,device,name]{
            const auto place=QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
            if (Launch::shortcut(place,name,device.key).isEmpty()) showNotice(tr("Could not create a shortcut on the desktop."));
            else showNotice(tr("A shortcut to %1 is on your desktop.").arg(name),true);
        })->setObjectName("desktopShortcut");
        const bool favorite=Mark::of(device.key).favorite;
        menu->addAction(ui::glyph(favorite?Icon::Starred:Icon::Star),favorite?tr("Remove from favorites"):tr("Add to favorites"),this,[this,device,favorite]{
            auto mark=Mark::of(device.key);mark.favorite=!favorite;
            Mark::set(device.key,mark);
            refreshDevices();
        })->setObjectName("favoriteComputer");
        menu->addAction(ui::glyph(Icon::Tag),tr("Group and tags…"),this,[this,device]{noteComputer(device);})->setObjectName("noteComputer");
    }
    // One that only another device can reach leaves the list with that one.
    if (!device.via.isEmpty()) return;
    menu->addAction(ui::glyph(Icon::Trash,Tone::Danger),tr("Remove from this list…"),this,[this,device,name]{
        if (QMessageBox::question(this,tr("Remove computer"),(device.place.isEmpty()?tr("Remove %1 from this list? To connect again, you need a new code from it."):
                                                            tr("Remove %1 from this list? To connect again, type its address.")).arg(name),
            QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
        // What was kept to sign in there over SSH goes too.
        for (const auto &h:SshHosts::devices()) if (h.device==device.key) Secrets::remove(h.account());
        if (!Saved::remove(device,false)) return showNotice(tr("Could not remove this computer."));
        refreshDevices();
    })->setObjectName("removeComputer");
}
void Home::joinCode(const QString &digits,const QList<QHostAddress> &also) {
    if (brand::clientOnly || busy()) return;
    if (!Code::valid(digits)) {
        const auto trouble=Code::trouble(digits);
        const int left=Code::length-int(digits.size());
        setError(!trouble.isEmpty()?trouble:tr("A code has %1 digits. %2 more to go.").arg(Code::length).arg(left));
        field->setFocus();return;
    }
    if (askAboutRelays([this,digits,also]{joinCode(digits,also);})) return;
    lastAttempt=[this,digits,also]{field->setText(Code::grouped(digits));joinCode(digits,also);};
    online=true;
    if (pages->currentIndex()!=3) previous=0;
    stopListeners();presence->cancel();
    search=std::make_unique<CodeSearch>();
    enterSession();
    stage(Stage::Connecting);
    status(tr("Looking for the other computer"),tr("Keep its code on the screen. This takes a few seconds."));
    qCInfo(lcApp)<<"Looks for the computer that shows the code someone typed.";
    connect(search.get(),&CodeSearch::found,this,[this](QString invitation){
        search.release()->deleteLater();
        // A code for the common list of someone's devices, typed in the other place.
        if (Circle::invites(invitation)) {leaveSession();return openCircle(invitation);}
        const auto parsed=DeviceId::verify(invitation);
        if (parsed.link.isEmpty() && (invitation.contains('#') || !Invite::parse(invitation).valid())) {
            leaveSession();
            return setError(tr("The other computer sent an invitation this version cannot use. Update %1 on both computers.").arg(product));
        }
        joinInvitation(parsed.link.isEmpty()?invitation:parsed.link);
    });
    connect(search.get(),&CodeSearch::failed,this,[this,digits](CodeSearch::Problem problem){
        search.release()->deleteLater();
        leaveSession();
        field->setText(Code::grouped(digits));
        codeFailed(int(problem));
    });
    // A call to everyone does not get to Tailscale, so those there are asked one by one.
    search->start(digits,relayAccess(),also+tailscaleAddresses);
}
void Home::codeFailed(int problem) {
    QString text;
    switch (CodeSearch::Problem(problem)) {
    case CodeSearch::Problem::Offline:
        text=tr("This computer has no internet connection, and nothing on this network shows that code.");break;
    case CodeSearch::Problem::NoWay:
        text=internetAccess->isChecked()?tr("Nothing on this network shows that code."):
            tr("Nothing on this network shows that code. To look further, turn on internet connections in Settings.");break;
    case CodeSearch::Problem::NotFound:
        text=tr("No computer shows that code right now. Check that its code is still on the screen, or choose Show code there again.");break;
    }
    qCInfo(lcApp).noquote()<<"The code led nowhere:"<<text;
    showNotice(text);
    offerRemedy(tr("Try again"),lastAttempt);
    field->setFocus();
}
}
