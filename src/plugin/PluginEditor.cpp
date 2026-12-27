#include "PluginEditor.h"
#include "nexus/TaskScheduler.h"
#include "nexus/AgentRegistry.h"
#include "nexus/MusicalGeneration.h"
#include "nexus/AudioGeneration.h"
#include "nexus/AudioUnderstanding.h"
#include "nexus/MultimodalAdaptive.h"
#include "nexus/MultimodalDecision.h"
#include <cmath>
#include <algorithm>
#include <stdexcept>
#ifdef NEXUS_HAS_LLAMA
#include "nexus/GgufModel.h"
#endif
namespace {
juce::String str(std::string_view s){return juce::String::fromUTF8(s.data(),static_cast<int>(s.size()));}
std::filesystem::path pathOf(const juce::File& f){return std::filesystem::u8path(f.getFullPathName().toStdString());}
juce::String pathText(const std::filesystem::path& p){auto u=p.u8string();return juce::String::fromUTF8(reinterpret_cast<const char*>(u.data()),static_cast<int>(u.size()));}
std::string agentId(int i){if(i==1)return "nexus";if(i>=2 && i<=17)return std::string(nexus::AgentRegistry::all()[static_cast<size_t>(i-2)].id);return {};}
nexus::MusicalContext readMidiContext(const juce::File& file){
    if(file.getSize()<=0||file.getSize()>2*1024*1024)throw std::runtime_error("MIDI: fichier vide ou supérieur à 2 Mio.");
    juce::FileInputStream input(file);
    juce::MidiFile midi;int type=-1;
    if(!input.openedOk()||!midi.readFrom(input,false,&type)||type<0||type>1||midi.getTimeFormat()<=0)
        throw std::runtime_error("MIDI: format 0/1 PPQ requis.");
    if(midi.getNumTracks()>256)throw std::runtime_error("MIDI: trop de pistes (256 maximum).");
    std::size_t eventCount=0;
    std::vector<nexus::MusicalNote> notes;
    std::vector<nexus::MeterSignature> meters;
    std::vector<nexus::ExpressionEvent> expression;
    std::vector<nexus::TempoEvent> tempos;
    for(int t=0;t<midi.getNumTracks();++t){
        std::array<std::optional<nexus::MusicalNote>,16*128> active{};
        std::array<int,16> programs{};programs.fill(-1);
        const auto* track=midi.getTrack(t);
        eventCount+=static_cast<std::size_t>(track->getNumEvents());
        if(eventCount>65536)throw std::runtime_error("MIDI: trop d’événements (65536 maximum).");
        for(int i=0;i<track->getNumEvents();++i){
            const auto& message=track->getEventPointer(i)->message;
            if(!message.isNoteOn()&&!message.isNoteOff()&&!message.isTempoMetaEvent()&&!message.isTimeSignatureMetaEvent()&&!message.isProgramChange()&&!message.isController()&&!message.isPitchWheel()&&!message.isChannelPressure()&&!message.isAftertouch())continue;
            const auto tick=message.getTimeStamp();
            if(!std::isfinite(tick)||tick<0||tick>10000000||std::floor(tick)!=tick)
                throw std::runtime_error("MIDI: position hors limites.");
            if(message.isTempoMetaEvent()){
                const auto us=message.getTempoSecondsPerQuarterNote()*1000000.0;
                if(tempos.size()>=128||!std::isfinite(us)||us<0.5||us>16777215.5)
                    throw std::runtime_error("MIDI: tempo invalide ou trop de tempos.");
                tempos.push_back({static_cast<std::int64_t>(tick),static_cast<int>(std::llround(us))});continue;
            }
            if(message.isTimeSignatureMetaEvent()){
                int numerator=0,denominator=0;message.getTimeSignatureInfo(numerator,denominator);
                if(meters.size()>=128)throw std::runtime_error("MIDI: trop de signatures rythmiques.");
                meters.push_back({static_cast<std::int64_t>(tick),numerator,denominator});continue;
            }
            if(message.isProgramChange()){programs[static_cast<std::size_t>(message.getChannel()-1)]=message.getProgramChangeNumber();continue;}
            if(message.isController()||message.isPitchWheel()||message.isChannelPressure()||message.isAftertouch()){
                if(expression.size()>=16384)throw std::runtime_error("MIDI: trop de contrôleurs expressifs.");
                nexus::ExpressionEvent e{static_cast<std::int64_t>(tick),t,message.getChannel()};
                if(message.isController()){e.kind=nexus::ExpressionEventKind::controlChange;e.number=message.getControllerNumber();e.value=message.getControllerValue();}
                else if(message.isPitchWheel()){e.kind=nexus::ExpressionEventKind::pitchBend;e.value=message.getPitchWheelValue();}
                else if(message.isChannelPressure()){e.kind=nexus::ExpressionEventKind::channelPressure;e.value=message.getChannelPressureValue();}
                else{e.kind=nexus::ExpressionEventKind::polyPressure;e.number=message.getNoteNumber();e.value=message.getAfterTouchValue();}
                expression.push_back(e);continue;
            }
            auto& note=active[static_cast<std::size_t>((message.getChannel()-1)*128+message.getNoteNumber())];
            if(message.isNoteOn()){
                if(note)throw std::runtime_error("MIDI: notes identiques superposées.");
                note=nexus::MusicalNote{message.getNoteNumber(),message.getVelocity(),static_cast<std::int64_t>(tick),0,message.getChannel(),t,programs[static_cast<std::size_t>(message.getChannel()-1)]};
            }else if(note){
                note->duration=static_cast<std::int64_t>(tick)-note->start;
                if(note->duration<=0||notes.size()>=4096)throw std::runtime_error("MIDI: durée ou quantité de notes invalide.");
                notes.push_back(*note);note.reset();
            }
        }
        for(const auto& note:active)if(note)throw std::runtime_error("MIDI: note sans fin.");
    }
    if(notes.empty())throw std::runtime_error("MIDI: aucune note.");
    return nexus::analyzeMusic(notes,midi.getTimeFormat(),meters,expression,tempos);
}
juce::File settings(){return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Liberty Music Software").getChildFile("NexusAI").getChildFile("models.xml");}
}
NexusEditor::NexusEditor(NexusProcessor& p):juce::AudioProcessorEditor(p){
    for(auto* c:std::initializer_list<juce::Component*>{&language_,&agents_,&models_,&title_,&subtitle_,&state_,&details_,&import_,&assign_,&remove_,&execute_,&cancel_,&midiImport_,&midiClear_,&generate_,&midiExport_,&audioGenerate_,&audioExport_,&stemsExport_,&audioUnderstand_,&sourceSeparate_,&audioClear_,&memoryClear_,&responseStyle_,&useful_,&revise_,&learningReset_,&focus_,&experience_,&profileSave_,&profileLoad_,&learningDetails_,&midiDetails_,&audioDetails_,&instruction_,&output_})addAndMakeVisible(c);
    title_.setText("LIBERTY NEXUS AI",juce::dontSendNotification);
    title_.setFont(juce::Font(juce::FontOptions(30.f,juce::Font::bold)));
    subtitle_.setText("NEURAL MULTIMODAL DECISION INTELLIGENCE / v0.7.7",juce::dontSendNotification);
    subtitle_.setColour(juce::Label::textColourId,juce::Colour(0xff70dfff));
    language_.addItem("Français",1);language_.addItem("English",2);language_.setSelectedId(1);
    agents_.addItem("NEXUS CENTRAL AI",1);
    int i=2;for(auto a:nexus::AgentRegistry::all())agents_.addItem(str(a.displayName),i++);
    agents_.setSelectedId(1);
    instruction_.setMultiLine(true);output_.setMultiLine(true);output_.setReadOnly(true);
    for(auto* b:{&import_,&assign_,&remove_,&execute_,&cancel_,&midiImport_,&midiClear_,&generate_,&midiExport_,&audioGenerate_,&audioExport_,&stemsExport_,&audioUnderstand_,&sourceSeparate_,&audioClear_,&memoryClear_,&useful_,&revise_,&learningReset_,&profileSave_,&profileLoad_})b->setColour(juce::TextButton::buttonColourId,juce::Colour(0xff193b55));
    language_.onChange=[this]{translate();refresh();};
    agents_.onChange=[this]{memory_.clear();learning_.invalidateFeedback();refresh();};models_.onChange=[this]{refresh();};
    import_.onClick=[this]{
        chooser_=std::make_unique<juce::FileChooser>("GGUF",juce::File{},"*.gguf");
        chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe=juce::Component::SafePointer<NexusEditor>(this)](const juce::FileChooser& fc){
            if(!safe||fc.getResult()==juce::File{})return;
            try{auto m=safe->manager_.importModel(pathOf(fc.getResult()));safe->refresh();for(size_t j=0;j<safe->entries_.size();++j)if(safe->entries_[j].id==m.id)safe->models_.setSelectedId(static_cast<int>(j+1));safe->persist();}
            catch(const std::exception& e){safe->state_.setText(str(e.what()),juce::dontSendNotification);}
        });
    };
    assign_.onClick=[this]{int n=models_.getSelectedId();if(n>0&&n<=static_cast<int>(entries_.size())){manager_.assign(agentId(agents_.getSelectedId()),entries_[static_cast<size_t>(n-1)].id);memory_.clear();learning_.invalidateFeedback();persist();refresh();}};
    remove_.onClick=[this]{int n=models_.getSelectedId();if(n>0&&n<=static_cast<int>(entries_.size())){manager_.remove(entries_[static_cast<size_t>(n-1)].id);memory_.clear();learning_.invalidateFeedback();persist();refresh();}};
    midiImport_.onClick=[this]{
        chooser_=std::make_unique<juce::FileChooser>("MIDI",juce::File{},"*.mid;*.midi");
        chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe=juce::Component::SafePointer<NexusEditor>(this)](const juce::FileChooser& fc){
            if(!safe||safe->busy_||fc.getResult()==juce::File{})return;
            try{auto context=readMidiContext(fc.getResult());safe->memory_.clear();safe->learning_.invalidateFeedback();safe->musicalContext_=std::move(context);safe->midiName_=fc.getResult().getFileName();safe->refresh();safe->state_.setText("MIDI analysé / MIDI analyzed",juce::dontSendNotification);}
            catch(const std::exception& e){
                auto message=str(e.what());
                if(safe->musicalContext_)message+=" / MIDI précédent conservé / Previous MIDI retained";
                safe->state_.setText(message,juce::dontSendNotification);
            }
        });
    };
    midiClear_.onClick=[this]{if(busy_)return;memory_.clear();learning_.invalidateFeedback();musicalContext_.reset();midiName_.clear();refresh();};
    execute_.onClick=[this]{run();};
    generate_.onClick=[this]{run(true);};
    midiExport_.onClick=[this]{exportMidi();};
    audioGenerate_.onClick=[this]{run(true,true);};
    audioExport_.onClick=[this]{exportAudio();};
    stemsExport_.onClick=[this]{exportStems();};
    audioUnderstand_.onClick=[this]{understandAudio();};
    audioClear_.onClick=[this]{if(!busy_){memory_.clear();learning_.invalidateFeedback();audioContext_.reset();audioName_.clear();refresh();}};
    memoryClear_.onClick=[this]{if(!busy_){memory_.clear();learning_.invalidateFeedback();refresh();}};
    responseStyle_.onChange=[this]{refresh();};
    focus_.onChange=[this]{profileChanged();};
    experience_.onChange=[this]{profileChanged();};
    profileSave_.onClick=[this]{saveProfile();};
    profileLoad_.onClick=[this]{loadProfile();};
    useful_.onClick=[this]{if(!busy_&&learning_.feedback(true)){state_.setText("Préférence renforcée / Preference reinforced",juce::dontSendNotification);refresh();}};
    revise_.onClick=[this]{if(!busy_&&learning_.feedback(false)){state_.setText("Retour enregistré / Feedback recorded",juce::dontSendNotification);refresh();}};
    learningReset_.onClick=[this]{if(!busy_){learning_.clear();responseStyle_.setSelectedId(1,juce::dontSendNotification);focus_.setSelectedId(1,juce::dontSendNotification);experience_.setSelectedId(1,juce::dontSendNotification);profileChanged();}};
    sourceSeparate_.onClick=[this]{separateAudio();};
    cancel_.onClick=[this]{if(cancelled_)cancelled_->store(true);state_.setText("Annulation / Cancelling…",juce::dontSendNotification);};
    restore();translate();refresh();
    setResizable(true,true);setResizeLimits(720,580,2000,1300);setSize(1100,710);
}
NexusEditor::~NexusEditor(){if(cancelled_)cancelled_->store(true);if(worker_.joinable())worker_.join();}
void NexusEditor::translate(){
    bool fr=language_.getSelectedId()==1;
    import_.setButtonText(fr?"Importer GGUF":"Import GGUF");assign_.setButtonText(fr?"Attribuer":"Assign");remove_.setButtonText(fr?"Retirer":"Remove");execute_.setButtonText(fr?"Exécuter":"Run");cancel_.setButtonText(fr?"Annuler":"Cancel");
    sourceSeparate_.setButtonText(fr?"Séparer WAV":"Separate WAV");
    sourceSeparate_.setTooltip(fr?"Séparation DSP H/P/R, 30 s maximum, export float32":"DSP H/P/R separation, up to 30 s, float32 export");
    audioUnderstand_.setButtonText(fr?"Analyser WAV":"Analyze WAV");
    audioClear_.setButtonText(fr?"Effacer WAV":"Clear WAV");
    const auto styleId=std::max(1,responseStyle_.getSelectedId());
    responseStyle_.clear(juce::dontSendNotification);
    responseStyle_.addItem(fr?"Format automatique":"Automatic format",1);
    for(unsigned i=0;i<4;++i)responseStyle_.addItem(str(nexus::responseStyleName(static_cast<nexus::ResponseStyle>(i),fr)),static_cast<int>(i)+2);
    responseStyle_.setSelectedId(styleId,juce::dontSendNotification);
    const auto focusId=std::max(1,focus_.getSelectedId()),levelId=std::max(1,experience_.getSelectedId());
    focus_.clear(juce::dontSendNotification);experience_.clear(juce::dontSendNotification);
    for(unsigned i=0;i<4;++i){
        focus_.addItem(str(nexus::workflowFocusName(static_cast<nexus::WorkflowFocus>(i),fr)),static_cast<int>(i)+1);
        experience_.addItem(str(nexus::experienceLevelName(static_cast<nexus::ExperienceLevel>(i),fr)),static_cast<int>(i)+1);
    }
    focus_.setSelectedId(focusId,juce::dontSendNotification);experience_.setSelectedId(levelId,juce::dontSendNotification);
    focus_.setTooltip(fr?"Approche explicite des conseils, sans modifier les mesures":"Explicit advisory focus, without changing measurements");
    experience_.setTooltip(fr?"Niveau d’expérience déclaré":"Self-declared experience level");
    profileSave_.setButtonText(fr?"Sauver profil":"Save profile");profileLoad_.setButtonText(fr?"Ouvrir profil":"Load profile");
    profileSave_.setTooltip(fr?"Exporter seulement l’approche et le niveau dans un fichier local":"Export only focus and level to a local file");
    profileLoad_.setTooltip(fr?"Importer un profil local, sans historique":"Import a local profile, without history");
    responseStyle_.setTooltip(fr?"Format de la prochaine réponse Exécuter":"Format of the next Run response");
    useful_.setButtonText(fr?"Utile":"Useful");revise_.setButtonText(fr?"À revoir":"Needs work");learningReset_.setButtonText(fr?"Réinit. profil":"Reset profile");
    memoryClear_.setTooltip(fr?"Effacer les échanges de la session, sans supprimer le WAV ou MIDI":"Clear session exchanges, keeping WAV and MIDI");
    audioClear_.setTooltip(fr?"Retirer le contexte WAV des prochaines réponses":"Remove WAV context from subsequent replies");
    audioUnderstand_.setTooltip(fr?"Analyse spectrale, dynamique, rythmique, tonale, timbrale et structurelle, WAV mono/stéréo, non destructive":"Spectral, dynamic, rhythmic, tonal, timbre and structure analysis, mono/stereo WAV, non-destructive");
    midiImport_.setButtonText(fr?"Analyser MIDI":"Analyze MIDI");midiClear_.setButtonText(fr?"Effacer MIDI":"Clear MIDI");
    generate_.setButtonText(fr?"Générer MIDI":"Generate MIDI");midiExport_.setButtonText(fr?"Exporter MIDI":"Export MIDI");
    audioGenerate_.setButtonText(fr?"Générer WAV":"Generate WAV");audioExport_.setButtonText(fr?"Exporter WAV":"Export WAV");
    stemsExport_.setButtonText(fr?"Stems":"Export stems");stemsExport_.setTooltip(fr?"Exporter les 7 stems et le mix dans un nouveau dossier":"Export seven stems and mix to a new folder");
    audioGenerate_.setTooltip(fr?"Composition et sound design neuronaux, synthèse locale":"Neural composition and sound design, local synthesis");
    instruction_.setTextToShowWhenEmpty(fr?"Décris ton objectif musical…":"Describe your musical goal…",juce::Colour(0xff8ba3bb));
}
nexus::LearningScope NexusEditor::learningScope() const{return {static_cast<unsigned>(std::max(1,agents_.getSelectedId())),musicalContext_.has_value(),audioContext_!=nullptr};}
std::optional<nexus::ResponseStyle> NexusEditor::selectedStyle() const{
    const auto id=responseStyle_.getSelectedId();if(id<2||id>5)return std::nullopt;
    return static_cast<nexus::ResponseStyle>(id-2);
}
nexus::PersonalProfile NexusEditor::profile() const{
    return {static_cast<nexus::WorkflowFocus>(std::clamp(focus_.getSelectedId(),1,4)-1),
            static_cast<nexus::ExperienceLevel>(std::clamp(experience_.getSelectedId(),1,4)-1)};
}
void NexusEditor::profileChanged(){
    memory_.clear();learning_.invalidateFeedback();refresh();
}
void NexusEditor::saveProfile(){
    if(busy_)return;
    const auto profileText=nexus::serializePersonalProfile(profile());
    chooser_=std::make_unique<juce::FileChooser>("Nexus profile",juce::File{},"*.nexusprofile");
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles|juce::FileBrowserComponent::warnAboutOverwriting,[safe=juce::Component::SafePointer<NexusEditor>(this),profileText](const juce::FileChooser& fc){
        if(!safe||safe->busy_||fc.getResult()==juce::File{})return;
        const auto file=fc.getResult();
        const bool ok=file.replaceWithData(profileText.data(),profileText.size());
        safe->state_.setText(ok?"Profil enregistré / Profile saved":"Erreur profil / Profile write failed",juce::dontSendNotification);
    });
}
void NexusEditor::loadProfile(){
    if(busy_)return;
    chooser_=std::make_unique<juce::FileChooser>("Nexus profile",juce::File{},"*.nexusprofile");
    chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe=juce::Component::SafePointer<NexusEditor>(this)](const juce::FileChooser& fc){
        if(!safe||safe->busy_||fc.getResult()==juce::File{})return;
        juce::FileInputStream input(fc.getResult());
        char bytes[64]{};
        const auto count=input.openedOk()?input.read(bytes,static_cast<int>(sizeof(bytes))):0;
        const auto parsed=count>0&&count<static_cast<int>(sizeof(bytes))&&input.isExhausted()?nexus::parsePersonalProfile(std::string_view(bytes,static_cast<std::size_t>(count))):std::nullopt;
        if(!parsed){safe->state_.setText("Profil invalide / Invalid profile",juce::dontSendNotification);return;}
        safe->focus_.setSelectedId(static_cast<int>(parsed->focus)+1,juce::dontSendNotification);
        safe->experience_.setSelectedId(static_cast<int>(parsed->level)+1,juce::dontSendNotification);
        safe->profileChanged();safe->state_.setText("Profil chargé / Profile loaded",juce::dontSendNotification);
    });
}
void NexusEditor::refresh(){
    auto old=models_.getSelectedId();std::string selected;if(old>0&&old<=static_cast<int>(entries_.size()))selected=entries_[static_cast<size_t>(old-1)].id;
    entries_=manager_.models();models_.clear(juce::dontSendNotification);
    int i=1,chosen=0;for(auto& m:entries_){models_.addItem(pathText(m.path.filename()),i);if(m.id==selected)chosen=i;++i;}
    models_.setSelectedId(chosen?chosen:(entries_.empty()?0:1),juce::dontSendNotification);
    auto a=manager_.assigned(agentId(agents_.getSelectedId()));bool fr=language_.getSelectedId()==1;
    details_.setText(a?pathText(a->path.filename())+" / "+juce::String(static_cast<double>(a->bytes)/1048576.0,1)+" MiB":(fr?"Aucun modèle attribué":"No model assigned"),juce::dontSendNotification);
    midiDetails_.setText(musicalContext_?midiName_+" / "+juce::String(static_cast<int>(musicalContext_->rhythm.notes))+(fr?" notes analysées":" notes analyzed"):(fr?"Aucun contexte MIDI":"No MIDI context"),juce::dontSendNotification);
    audioDetails_.setText(audioContext_?audioName_+" / "+juce::String(double(audioContext_->frames)/audioContext_->sampleRate,1)+" s":(fr?"Aucun contexte WAV":"No WAV context"),juce::dontSendNotification);
    memoryClear_.setButtonText((fr?juce::String("Vider mémoire : "):juce::String("Clear memory: "))+juce::String(static_cast<int>(memory_.size())));
    memoryClear_.setEnabled(!busy_&&memory_.size()>0);agents_.setEnabled(!busy_);
    const auto choice=learning_.choose(learningScope(),selectedStyle());
    learningDetails_.setText((choice.learned?(fr?juce::String("Appris : "):juce::String("Learned: ")):juce::String())+str(nexus::responseStyleName(choice.style,fr)),juce::dontSendNotification);
    focus_.setEnabled(!busy_);experience_.setEnabled(!busy_);profileSave_.setEnabled(!busy_);profileLoad_.setEnabled(!busy_);responseStyle_.setEnabled(!busy_);useful_.setEnabled(!busy_&&learning_.canRate());revise_.setEnabled(!busy_&&learning_.canRate());learningReset_.setEnabled(!busy_);
    audioUnderstand_.setEnabled(!busy_);sourceSeparate_.setEnabled(!busy_);audioClear_.setEnabled(!busy_&&audioContext_!=nullptr);
    midiImport_.setEnabled(!busy_);midiClear_.setEnabled(!busy_&&musicalContext_.has_value());
    import_.setEnabled(!busy_);assign_.setEnabled(!busy_&&!entries_.empty());remove_.setEnabled(!busy_&&!entries_.empty());execute_.setEnabled(!busy_&&a.has_value());cancel_.setEnabled(busy_);generate_.setEnabled(!busy_&&a.has_value());midiExport_.setEnabled(!busy_&&generatedMidi_!=nullptr);audioGenerate_.setEnabled(!busy_&&a.has_value());audioExport_.setEnabled(!busy_&&generatedAudio_!=nullptr);stemsExport_.setEnabled(!busy_&&generatedStems_!=nullptr);
}
void NexusEditor::persist(){
    juce::XmlElement root("NexusModels");
    for(auto& m:manager_.models()){auto* x=root.createNewChildElement("Model");x->setAttribute("path",pathText(m.path));}
    for(int i=1;i<=17;++i)if(auto m=manager_.assigned(agentId(i))){auto* x=root.createNewChildElement("Assignment");x->setAttribute("agent",str(agentId(i)));x->setAttribute("path",pathText(m->path));}
    auto f=settings();if(!f.getParentDirectory().createDirectory().wasOk()||!root.writeTo(f))state_.setText("Erreur / Settings write failed",juce::dontSendNotification);
}
void NexusEditor::restore(){
    auto root=juce::XmlDocument::parse(settings());if(!root||!root->hasTagName("NexusModels"))return;
    for(auto* x:root->getChildIterator())if(x->hasTagName("Model"))try{manager_.importModel(pathOf(juce::File(x->getStringAttribute("path"))));}catch(...){}
    for(auto* x:root->getChildIterator())if(x->hasTagName("Assignment"))try{auto m=manager_.importModel(pathOf(juce::File(x->getStringAttribute("path"))));manager_.assign(x->getStringAttribute("agent").toStdString(),m.id);}catch(...){}
}
void NexusEditor::exportMidi(){
    if(busy_||!generatedMidi_)return;
    auto data=generatedMidi_;
    const bool fr=language_.getSelectedId()==1;
    chooser_=std::make_unique<juce::FileChooser>(fr?"Exporter le MIDI":"Export MIDI",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Nexus-sketch.mid"),"*.mid;*.midi");
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles|juce::FileBrowserComponent::warnAboutOverwriting,
        [safe=juce::Component::SafePointer<NexusEditor>(this),data](const juce::FileChooser& fc){
        if(!safe||safe->busy_||safe->generatedMidi_!=data||fc.getResult()==juce::File{})return;
        auto file=fc.getResult();
        if(!file.hasFileExtension("mid;midi")){
            safe->state_.setText("Extension .mid ou .midi requise / required",juce::dontSendNotification);return;
        }
        const bool ok=file.replaceWithData(data->data(),data->size());
        safe->state_.setText(ok?"MIDI exporté / MIDI exported":"Échec export MIDI / MIDI export failed",juce::dontSendNotification);
    });
}
void NexusEditor::exportAudio(){
    if(busy_||!generatedAudio_)return;
    auto data=generatedAudio_;
    const bool fr=language_.getSelectedId()==1;
    chooser_=std::make_unique<juce::FileChooser>(fr?"Exporter l’audio":"Export audio",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Nexus-sketch.wav"),"*.wav");
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles|juce::FileBrowserComponent::warnAboutOverwriting,
        [safe=juce::Component::SafePointer<NexusEditor>(this),data](const juce::FileChooser& fc){
        if(!safe||safe->busy_||safe->generatedAudio_!=data||fc.getResult()==juce::File{})return;
        auto file=fc.getResult();
        if(!file.hasFileExtension("wav")){
            safe->state_.setText("Extension .wav requise / required",juce::dontSendNotification);return;
        }
        const bool ok=file.replaceWithData(data->data(),data->size());
        safe->state_.setText(ok?"WAV exporté / WAV exported":"Échec export WAV / WAV export failed",juce::dontSendNotification);
    });
}
void NexusEditor::exportStems(){
    if(busy_||!generatedStems_)return;
    auto data=generatedStems_;
    const bool fr=language_.getSelectedId()==1;
    chooser_=std::make_unique<juce::FileChooser>(fr?"Choisir le dossier parent des stems":"Choose stems parent folder",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory));
    chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectDirectories,
        [safe=juce::Component::SafePointer<NexusEditor>(this),data](const juce::FileChooser& fc){
        if(!safe||safe->busy_||safe->generatedStems_!=data||!fc.getResult().isDirectory())return;
        if(safe->worker_.joinable())safe->worker_.join();
        auto parent=pathOf(fc.getResult());
        safe->cancelled_=std::make_shared<std::atomic_bool>(false);
        safe->busy_=true;safe->refresh();safe->state_.setText("Export des stems… / Exporting stems…",juce::dontSendNotification);
        safe->worker_=std::thread([safe,data,parent,cancelled=safe->cancelled_]{
            std::string message;
            try{
                const auto folder=nexus::exportMultitrackAudio(*data,parent,cancelled.get());
                message="Stems exportés / Stems exported: "+pathText(folder).toStdString();
            }catch(const std::exception& e){message=e.what();}catch(...){message="Erreur export stems / Stem export failed";}
            juce::MessageManager::callAsync([safe,message]{
                if(safe){safe->busy_=false;safe->state_.setText(str(message),juce::dontSendNotification);safe->refresh();}
            });
        });
    });
}
void NexusEditor::understandAudio(){
    if(busy_)return;
    const bool fr=language_.getSelectedId()==1;
    chooser_=std::make_unique<juce::FileChooser>(fr?"Analyser un fichier WAV":"Analyze a WAV file",juce::File{},"*.wav");
    chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,
        [safe=juce::Component::SafePointer<NexusEditor>(this),fr](const juce::FileChooser& fc){
        if(!safe||safe->busy_||fc.getResult()==juce::File{})return;
        if(safe->worker_.joinable())safe->worker_.join();
        const auto file=pathOf(fc.getResult());
        const auto id=agentId(safe->agents_.getSelectedId());
        const auto assigned=safe->manager_.assigned(id);
        const auto modelPath=assigned?std::optional<std::filesystem::path>(assigned->path):std::nullopt;
        const auto midi=safe->musicalContext_;
        const auto name=fc.getResult().getFileName();
        auto goal=safe->instruction_.getText().toStdString();
        if(goal.size()>1000){safe->state_.setText(fr?"Instruction trop longue (1000 octets maximum)":"Instruction too long (1000 bytes maximum)",juce::dontSendNotification);return;}
        safe->cancelled_=std::make_shared<std::atomic_bool>(false);
        safe->learning_.invalidateFeedback();safe->busy_=true;safe->refresh();safe->state_.setText(fr?"Analyse WAV locale…":"Local WAV analysis…",juce::dontSendNotification);
        safe->worker_=std::thread([safe,file,id,modelPath,goal,fr,midi,name,cancelled=safe->cancelled_]{
            std::string report,rememberedAnswer;bool ok=false;
            const auto rememberedGoal=goal.empty()?(fr?std::string("Interpréter les mesures disponibles."):std::string("Interpret the available measurements.")):goal;
            std::shared_ptr<const nexus::AudioUnderstanding> snapshot;
            try{
                auto lease=nexus::sharedScheduler().acquire(0,cancelled);
                snapshot=std::make_shared<const nexus::AudioUnderstanding>(nexus::understandWavFile(file,cancelled.get()));
                const auto* symbolic=midi?&*midi:nullptr;
                report=nexus::audioUnderstandingSummary(*snapshot,fr)+"\n\n"+nexus::multimodalSummary(symbolic,snapshot.get(),fr);ok=true;
#ifdef NEXUS_HAS_LLAMA
                if(modelPath){
                    try{
                        auto model=nexus::makeGgufModel(cancelled,{},nexus::ComputeMode::automatic,256);
                        model->load(*modelPath);
                        const auto advice=model->infer(nexus::multimodalPrompt(rememberedGoal,id,symbolic,snapshot.get(),fr),id);
                        report+=fr?"\n\nInterprétation du modèle (non vérifiée) :\n":"\n\nModel interpretation (unverified):\n";
                        report+=advice;rememberedAnswer=advice;
                    }catch(const std::exception& e){report+=fr?"\n\nInterprétation indisponible : ":"\n\nInterpretation unavailable: ";report+=e.what();}
                }else
#endif
                report+=fr?"\n\nMesures et contexte déterministes : aucun modèle local disponible.":"\n\nDeterministic measurements and context: no local model available.";
            }catch(const std::exception& e){report=e.what();}catch(...){report=fr?"Erreur analyse audio":"Audio analysis failed";}
            juce::MessageManager::callAsync([safe,report,ok,fr,cancelled,snapshot,name,rememberedGoal,rememberedAnswer]{
                if(!safe)return;
                safe->busy_=false;
                if(!cancelled->load()){
                    if(ok&&snapshot){safe->memory_.clear();safe->audioContext_=snapshot;safe->audioName_=name;
                        safe->memory_.remember(rememberedGoal,rememberedAnswer);}
                    safe->output_.setText(str(report)+(!ok&&safe->audioContext_?(fr?"\nWAV précédent conservé.":"\nPrevious WAV retained."):""));
                }
                safe->state_.setText(cancelled->load()?(fr?"Annulé":"Cancelled"):(ok?(fr?"Analyse terminée":"Analysis complete"):(fr?"Erreur analyse":"Analysis error")),juce::dontSendNotification);
                safe->refresh();
            });
        });
    });
}
void NexusEditor::separateAudio(){
    if(busy_)return;
    const bool fr=language_.getSelectedId()==1;
    chooser_=std::make_unique<juce::FileChooser>(fr?"WAV à séparer":"WAV to separate",juce::File{},"*.wav");
    chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,
        [safe=juce::Component::SafePointer<NexusEditor>(this),fr](const juce::FileChooser& fc){
        if(!safe||safe->busy_||fc.getResult()==juce::File{})return;
        const auto file=pathOf(fc.getResult());
        juce::MessageManager::callAsync([safe,file,fr]{
            if(!safe||safe->busy_)return;
            safe->chooser_=std::make_unique<juce::FileChooser>(fr?"Dossier parent de séparation":"Separation parent folder",
                juce::File::getSpecialLocation(juce::File::userDocumentsDirectory));
            safe->chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectDirectories,
                [safe,file,fr](const juce::FileChooser& dir){
                if(!safe||safe->busy_||!dir.getResult().isDirectory())return;
                const auto parent=pathOf(dir.getResult());
                if(safe->worker_.joinable())safe->worker_.join();
                const auto id=agentId(safe->agents_.getSelectedId());const auto assigned=safe->manager_.assigned(id);
                const auto modelPath=assigned?std::optional<std::filesystem::path>(assigned->path):std::nullopt;
                safe->cancelled_=std::make_shared<std::atomic_bool>(false);
                safe->learning_.invalidateFeedback();safe->busy_=true;safe->refresh();safe->state_.setText(fr?"Séparation DSP locale…":"Local DSP separation…",juce::dontSendNotification);
                safe->worker_=std::thread([safe,file,parent,fr,id,modelPath,cancelled=safe->cancelled_]{
                    std::string report;bool ok=false;
                    try{
                        auto lease=nexus::sharedScheduler().acquire(0,cancelled);
                        const auto result=nexus::separateWavFile(file,cancelled.get());
                        const auto folder=nexus::exportSeparatedAudio(result,parent,cancelled.get());
                        report=nexus::sourceSeparationSummary(result,fr)+"\n"+pathText(folder).toStdString();ok=true;
#ifdef NEXUS_HAS_LLAMA
                        if(modelPath&&!cancelled->load()){
                            try{
                                auto model=nexus::makeGgufModel(cancelled,{},nexus::ComputeMode::automatic,128);
                                model->load(*modelPath);
                                report+=fr?"\n\nInterprétation du modèle (non vérifiée) :\n":"\n\nModel interpretation (unverified):\n";
                                report+=model->infer(nexus::sourceSeparationPrompt(result,fr),id);
                            }catch(const std::exception& e){report+="\n";report+=e.what();}
                        }
#endif
                    }catch(const std::exception& e){report=e.what();}catch(...){report=fr?"Erreur séparation":"Separation failed";}
                    juce::MessageManager::callAsync([safe,report,ok,fr,cancelled]{
                        if(!safe)return;
                        safe->busy_=false;safe->output_.setText(str(report));
                        safe->state_.setText(ok?(fr?"Stems DSP exportés":"DSP stems exported"):(cancelled->load()?(fr?"Annulé":"Cancelled"):(fr?"Erreur séparation":"Separation error")),juce::dontSendNotification);
                        safe->refresh();
                    });
                });
            });
        });
    });
}
void NexusEditor::run(bool generate,bool audio){
    if(busy_)return;
    auto id=agentId(agents_.getSelectedId());auto m=manager_.assigned(id);auto prompt=instruction_.getText().toStdString();if(!m||prompt.empty())return;
#ifdef NEXUS_HAS_LLAMA
    const auto soundGoal=prompt;
    const bool fused=!generate&&audioContext_!=nullptr;
    const bool fr=language_.getSelectedId()==1;
    std::string fusionReport;
    nexus::AdaptivePlan adaptivePlan;
    nexus::DecisionPlan decisionPlan;
    try{if(!generate){adaptivePlan=nexus::adaptMultimodal(musicalContext_?&*musicalContext_:nullptr,audioContext_.get());decisionPlan=nexus::decideMultimodal(id,musicalContext_?&*musicalContext_:nullptr,audioContext_.get());fusionReport=nexus::adaptiveSummary(adaptivePlan,fr)+"\n\n"+nexus::decisionSummary(decisionPlan,fr)+"\n\n";}
        if(fused){const auto f=nexus::fuseMultimodalContext(musicalContext_?&*musicalContext_:nullptr,audioContext_.get());
        fusionReport+=nexus::contextFusionSummary(f,fr)+"\n"+nexus::multimodalReasoningSummary(nexus::reasonMultimodal(f),fr)+"\n\n";}
        prompt=generate?nexus::generationPrompt(prompt,id,musicalContext_):nexus::multimodalPrompt(prompt,id,musicalContext_?&*musicalContext_:nullptr,audioContext_.get(),fr);}catch(const std::exception& e){state_.setText(str(e.what()),juce::dontSendNotification);return;}
    const auto choice=learning_.choose(learningScope(),selectedStyle());
    const auto learnedPrompt=generate?nexus::DecisionPrompt{}:nexus::prepareDecisionPrompt(prompt,decisionPlan,adaptivePlan,choice.style,profile(),memory_,fr);
    learning_.invalidateFeedback();
    if(generate){generatedMidi_.reset();generatedAudio_.reset();generatedStems_.reset();}
    if(worker_.joinable())worker_.join();
    cancelled_=std::make_shared<std::atomic_bool>(false);
    busy_=true;refresh();state_.setText(audio?"Génération WAV locale / Local WAV generation…":generate?"Génération MIDI locale / Local MIDI generation…":"Inférence locale / Local inference…",juce::dontSendNotification);
    auto safe=juce::Component::SafePointer<NexusEditor>(this);
    worker_=std::thread([safe,path=m->path,id,prompt,soundGoal,generate,audio,fused,fr,fusionReport,learnedPrompt,choice,cancelled=cancelled_]{
        std::string result;bool ok=false;unsigned recalled=0;bool omitted=false,styleApplied=false,profileApplied=false,adaptiveApplied=false,decisionApplied=false;
        std::shared_ptr<const std::vector<std::uint8_t>> midi,wav;
        std::shared_ptr<const nexus::GeneratedMultitrack> stems;
        try{
            auto lease=nexus::sharedScheduler().acquire(0,cancelled);
            { // Release the generation/inference model before loading any audio-stage model.
                auto model=generate?nexus::makeGgufGenerationModel(cancelled):nexus::makeGgufModel(cancelled,[safe,fused,fr,fusionReport,cancelled](std::string_view partial){
                    auto copy=std::string(partial);juce::MessageManager::callAsync([safe,copy,fused,fr,fusionReport,cancelled]{if(safe&&!cancelled->load())safe->output_.setText(str(fusionReport)+(fused?juce::String(fr?"Interprétation multimodale non vérifiée :\n":"Unverified multimodal interpretation:\n"):juce::String())+str(copy));});
                });
                nexus::LocalInference backend(std::move(model));backend.load(path);
                if(generate)result=backend.execute(prompt,id);
                else{auto reply=nexus::executeDecisionPrompt(backend,id,learnedPrompt);result=std::move(reply.adaptive.text);recalled=reply.adaptive.recalled;omitted=reply.adaptive.historyOmitted;styleApplied=reply.adaptive.styleApplied;profileApplied=reply.adaptive.profileApplied;adaptiveApplied=reply.adaptive.guidanceApplied;decisionApplied=reply.decisionApplied;}
            }
            if(generate){
                auto finalized=nexus::finalizeGeneration(result);
                const auto& plan=finalized.plan;
                const auto& music=finalized.music;
                std::string audioSummary;
                if(audio){
                    auto tone=nexus::makeGgufToneModel(cancelled);
                    tone->load(path);
                    const auto toneOutput=tone->infer(nexus::audioTonePrompt(soundGoal,plan),id);
                    tone.reset();
                    const auto design=nexus::parseAudioToneDesign(toneOutput);
                    auto instrument=nexus::makeGgufInstrumentModel(cancelled);
                    instrument->load(path);
                    const auto instrumentOutput=instrument->infer(nexus::instrumentPrompt(soundGoal,plan,design),id);
                    instrument.reset();
                    const auto instruments=nexus::parseInstrumentDesign(instrumentOutput);
                    auto rendered=nexus::renderMultitrackAudio(finalized,design,instruments,cancelled.get());
                    auto mixer=nexus::makeGgufMixModel(cancelled);
                    mixer->load(path);
                    const auto mixOutput=mixer->infer(nexus::mixPrompt(soundGoal,rendered),id);
                    mixer.reset();
                    const auto mixing=nexus::parseMixDesign(mixOutput);
                    auto spatialModel=nexus::makeGgufSpatialModel(cancelled);
                    spatialModel->load(path);
                    const auto spatialOutput=spatialModel->infer(nexus::spatialPrompt(soundGoal,plan.bpm,mixing,rendered),id);
                    spatialModel.reset();
                    const auto spatial=nexus::parseSpatialDesign(spatialOutput);
                    rendered=nexus::mixAndMasterSpatialMultitrack(std::move(rendered),mixing,spatial,plan.bpm,cancelled.get());
                    auto masterModel=nexus::makeGgufMasterModel(cancelled);
                    masterModel->load(path);
                    const auto masterOutput=masterModel->infer(nexus::masterPrompt(soundGoal,rendered,cancelled.get()),id);
                    masterModel.reset();
                    rendered=nexus::masterAnalyzedMultitrack(std::move(rendered),nexus::parseMasterDesign(masterOutput),cancelled.get());
                    auto qualityModel=nexus::makeGgufQualityModel(cancelled);
                    qualityModel->load(path);
                    const auto qualityOutput=qualityModel->infer(nexus::qualityPrompt(soundGoal,rendered,cancelled.get()),id);
                    qualityModel.reset();
                    rendered=nexus::correctAudioQuality(std::move(rendered),nexus::parseQualityDesign(qualityOutput),cancelled.get());
                    const auto measured=nexus::verifyFinalAudio(rendered,cancelled.get());
                    audioSummary="\n\nWAV stéréo / stereo 48 kHz PCM16 - "+std::to_string(rendered.mix.frames/static_cast<double>(nexus::audioGenerationSampleRate))+
                        " s\nComposition, timbres et instruments neuronaux, synthèse locale / Neural composition, tones and instruments, local synthesis\n"+nexus::audioToneSummary(design)+"\n"+toneOutput+"\n\n"+nexus::instrumentSummary(instruments)+"\n"+instrumentOutput;
                    audioSummary+="\n\nContrôle audio final réussi / Final audio gate passed\n7 stems mixés et alignés / mixed aligned stems — gain commun / shared gain";
                    audioSummary+="\n"+nexus::mixSummary(mixing)+"\n"+mixOutput+"\n"+nexus::spatialSummary(spatial)+"\n"+spatialOutput+
                        "\nPeak: "+std::to_string(20*std::log10(rendered.mix.peak))+" dBFS; RMS: "+
                        std::to_string(20*std::log10(rendered.mix.rms))+" dBFS\n"+masterOutput+"\n"+qualityOutput+"\nLimiter minimum gain: "+std::to_string(rendered.limiterMinGain)+"; safety gain: "+std::to_string(rendered.qualityGain)+"\n"+nexus::analysisSummary(measured)+"\n"+nexus::spectralOverlapSummary(rendered,cancelled.get());
                    stems=std::make_shared<const nexus::GeneratedMultitrack>(std::move(rendered));
                    wav=std::shared_ptr<const std::vector<std::uint8_t>>(stems,&stems->mix.wav);
                }
                midi=std::make_shared<const std::vector<std::uint8_t>>(std::move(finalized.midi));
                result=std::to_string(music.endTick/(4*music.ppq))+" mesures / bars - "+std::to_string(plan.bpm)+" BPM - "+std::to_string(music.notes.size())+
                    " notes - "+std::to_string(music.trackPrograms?7:4)+" pistes / tracks\n\n"+"Motifs sources / Source motifs\n"+nexus::generatedHarmonySummary(plan)+"\n\n"+nexus::generatedMelodySummary(plan)+"\n\n"+nexus::generatedRhythmSummary(plan)+"\n\n"+nexus::generatedArrangementSummary(plan)+"\n\n"+nexus::generatedOrchestrationSummary(plan)+"\n\n"+nexus::generatedExpressionSummary(plan)+"\n\n"+nexus::generatedStyleSummary(plan)+"\n\n"+nexus::generatedReasoningSummary(plan)+"\n\n"+result+"\n\nExporter MIDI / Export MIDI"+audioSummary;
            }
            ok=true;
        }catch(const std::exception& e){result=e.what();}catch(...){result="Erreur inconnue du moteur neuronal.";}
        juce::MessageManager::callAsync([safe,result,ok,cancelled,midi,wav,stems,generate,audio,fused,fr,fusionReport,soundGoal,recalled,omitted,styleApplied,profileApplied,profileRequested=learnedPrompt.adaptive.personalized.profileRequested,adaptiveApplied,decisionApplied,allowHistory=learnedPrompt.adaptive.plan.allowHistory(),choice]{
            if(safe){
                const bool valid=ok&&!cancelled->load();
                if(!generate&&valid){
                    if(allowHistory)safe->memory_.remember(soundGoal,result);
                    if(styleApplied&&result.find_first_not_of(" \t\r\n")!=std::string::npos)safe->learning_.completed(choice);
                }
                if(generate&&valid){safe->generatedMidi_=midi;safe->generatedAudio_=wav;safe->generatedStems_=stems;}
                const auto styleReport=!generate&&valid?(fr?juce::String("Format : "):juce::String("Format: "))+(styleApplied?str(nexus::responseStyleName(choice.style,fr)):(fr?juce::String("non appliqué (limite de contexte)"):juce::String("not applied (context limit)"))+"\n":juce::String();
                const auto profileReport=!generate&&valid&&profileRequested?(profileApplied?(fr?juce::String("Profil : appliqué\n"):juce::String("Profile: applied\n")):(fr?juce::String("Profil : omis (limite de contexte)\n"):juce::String("Profile: omitted (context limit)\n"))):juce::String();
                const auto adaptiveReport=!generate&&valid?(adaptiveApplied?(fr?juce::String("Consigne adaptative : appliquée\n"):juce::String("Adaptive guidance: applied\n")):(fr?juce::String("Consigne adaptative : omise (limite de contexte)\n"):juce::String("Adaptive guidance: omitted (context limit)\n"))):juce::String();
                const auto decisionReport=!generate&&valid?(decisionApplied?(fr?juce::String("Plan décisionnel : transmis au modèle\n"):juce::String("Decision plan: supplied to model\n")):(fr?juce::String("Plan décisionnel : omis du modèle (limite de contexte)\n"):juce::String("Decision plan: omitted from model (context limit)\n"))):juce::String();
                const auto memoryReport=!generate&&valid?(fr?juce::String("Historique utilisé : "):juce::String("History used: "))+juce::String(static_cast<int>(recalled))+(omitted?(fr?" (partiel ou omis)":" (partial or omitted)"):"")+"\n\n":juce::String();
                if(!cancelled->load())safe->output_.setText(styleReport+profileReport+adaptiveReport+decisionReport+memoryReport+str(fusionReport)+(fused&&ok?juce::String(fr?"Interprétation multimodale non vérifiée :\n":"Unverified multimodal interpretation:\n"):juce::String())+str(result));
                safe->busy_=false;
                safe->state_.setText(cancelled->load()?"Annulé / Cancelled":(valid?(audio?"WAV et MIDI prêts / WAV and MIDI ready":generate?"MIDI prêt / MIDI ready":"Terminé / Finished"):"Erreur / Error"),juce::dontSendNotification);
                safe->refresh();
            }
        });
    });
#else
    (void)generate;(void)audio;
    state_.setText("Runtime GGUF indisponible / unavailable",juce::dontSendNotification);
#endif
}
void NexusEditor::paint(juce::Graphics& g){
    g.fillAll(juce::Colour(0xff090f1c));auto b=getLocalBounds().toFloat();
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff1a2947),0,0,juce::Colour(0xff090f1c),b.getRight(),b.getBottom(),false));g.fillRoundedRectangle(b.reduced(8),16);
    g.setColour(juce::Colour(0xff315f83));g.drawRoundedRectangle(b.reduced(12),14,1);
}
void NexusEditor::resized(){
    auto r=getLocalBounds().reduced(24);auto top=r.removeFromTop(44);language_.setBounds(top.removeFromRight(140));title_.setBounds(top);subtitle_.setBounds(r.removeFromTop(28));r.removeFromTop(12);
    auto row=r.removeFromTop(34);agents_.setBounds(row.removeFromLeft(row.getWidth()/2).reduced(3));models_.setBounds(row.reduced(3));
    row=r.removeFromTop(38);int w=row.getWidth()/3;import_.setBounds(row.removeFromLeft(w).reduced(3));assign_.setBounds(row.removeFromLeft(w).reduced(3));remove_.setBounds(row.reduced(3));details_.setBounds(r.removeFromTop(28));
    row=r.removeFromTop(34);const int actionWidth=std::min(130,row.getWidth()/5);midiImport_.setBounds(row.removeFromLeft(actionWidth).reduced(3));midiClear_.setBounds(row.removeFromLeft(actionWidth).reduced(3));memoryClear_.setBounds(row.removeFromLeft(actionWidth).reduced(3));midiDetails_.setBounds(row.reduced(3));
    row=r.removeFromTop(34);audioUnderstand_.setBounds(row.removeFromLeft(actionWidth).reduced(3));audioClear_.setBounds(row.removeFromLeft(actionWidth).reduced(3));sourceSeparate_.setBounds(row.removeFromLeft(actionWidth).reduced(3));audioDetails_.setBounds(row.reduced(3));
    row=r.removeFromTop(34);const int styleWidth=std::min(190,row.getWidth()/3);responseStyle_.setBounds(row.removeFromLeft(styleWidth).reduced(3));
    const int feedbackWidth=std::min(112,row.getWidth()/4);useful_.setBounds(row.removeFromLeft(feedbackWidth).reduced(3));revise_.setBounds(row.removeFromLeft(feedbackWidth).reduced(3));learningReset_.setBounds(row.removeFromLeft(feedbackWidth).reduced(3));learningDetails_.setBounds(row.reduced(3));
    row=r.removeFromTop(34);const int profileWidth=row.getWidth()/4;focus_.setBounds(row.removeFromLeft(profileWidth).reduced(3));experience_.setBounds(row.removeFromLeft(profileWidth).reduced(3));profileSave_.setBounds(row.removeFromLeft(profileWidth).reduced(3));profileLoad_.setBounds(row.reduced(3));
    state_.setBounds(r.removeFromBottom(28));auto controls=r.removeFromBottom(38);int controlWidth=controls.getWidth()/7;execute_.setBounds(controls.removeFromLeft(controlWidth).reduced(3));generate_.setBounds(controls.removeFromLeft(controlWidth).reduced(3));midiExport_.setBounds(controls.removeFromLeft(controlWidth).reduced(3));audioGenerate_.setBounds(controls.removeFromLeft(controlWidth).reduced(3));audioExport_.setBounds(controls.removeFromLeft(controlWidth).reduced(3));stemsExport_.setBounds(controls.removeFromLeft(controlWidth).reduced(3));cancel_.setBounds(controls.reduced(3));instruction_.setBounds(r.removeFromTop(r.getHeight()/3).reduced(3));output_.setBounds(r.reduced(3));
}


